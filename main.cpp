#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <regex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#pragma comment(lib, "Ws2_32.lib")

namespace {
struct Incident {
    std::string id, type, location;
    int people = 1, severity = 1, score = 0;
    virtual ~Incident() = default;
    virtual std::string category() const = 0;
    bool operator<(const Incident& other) const { return score < other.score; }
    virtual std::string json() const;
};
struct Flood final : Incident { std::string category() const override { return "flood"; } };
struct Fire final : Incident { std::string category() const override { return "fire"; } };
struct Earthquake final : Incident { std::string category() const override { return "earthquake"; } };
struct GeneralIncident final : Incident { std::string category() const override { return "general"; } };

struct Resource {
    std::string name, type, location;
    bool available = true;
    virtual ~Resource() = default;
    virtual int estimateTime(int distance) const = 0;
};
struct Ambulance final : Resource { int estimateTime(int d) const override { return static_cast<int>(std::ceil(d * 1.1)); } };
struct FireTruck final : Resource { int estimateTime(int d) const override { return static_cast<int>(std::ceil(d * 1.3)); } };
struct RescueBoat final : Resource { int estimateTime(int d) const override { return static_cast<int>(std::ceil(d * 1.5)); } };
struct MedicalTeam final : Resource { int estimateTime(int d) const override { return d; } };

std::string escapeJson(const std::string& value) {
    std::string out;
    for (char c : value) { if (c == '"' || c == '\\') out.push_back('\\'); if (c == '\n' || c == '\r') out.push_back(' '); else out.push_back(c); }
    return out;
}
std::string Incident::json() const {
    return "{\"id\":\"" + escapeJson(id) + "\",\"type\":\"" + escapeJson(type) + "\",\"location\":\"" + escapeJson(location) + "\",\"people\":" + std::to_string(people) + ",\"severity\":" + std::to_string(severity) + ",\"score\":" + std::to_string(score) + "}";
}
std::string jsonString(const std::string& body, const std::string& key, const std::string& fallback = "") {
    const auto keyAt = body.find("\"" + key + "\"");
    if (keyAt == std::string::npos) return fallback;
    auto at = body.find(':', keyAt + key.size() + 2);
    if (at == std::string::npos) return fallback;
    ++at;
    while (at < body.size() && std::isspace(static_cast<unsigned char>(body[at]))) ++at;
    if (at == body.size() || body[at++] != '"') return fallback;
    std::string value;
    while (at < body.size()) {
        char c = body[at++];
        if (c == '"') return value;
        if (c == '\\' && at < body.size()) {
            char escaped = body[at++];
            if (escaped == 'n' || escaped == 'r') value.push_back(' ');
            else if (escaped == 't') value.push_back('\t');
            else value.push_back(escaped);
        } else value.push_back(c);
    }
    return fallback;
}
int jsonInt(const std::string& body, const std::string& key, int fallback) {
    std::smatch match;
    if (!std::regex_search(body, match, std::regex("\\\"" + key + "\\\"\\s*:\\s*(-?\\d+)"))) return fallback;
    try { return std::stoi(match[1].str()); } catch (...) { return fallback; }
}

class CityGraph {
    std::map<std::string, std::vector<std::pair<std::string, int>>> edges;
    std::vector<std::pair<std::string, std::string>> blocked;
public:
    CityGraph() {
        auto road = [&](const std::string& a, const std::string& b, int d) { edges[a].push_back({b,d}); edges[b].push_back({a,d}); };
        road("North Ward","Civic Centre",4); road("Civic Centre","East Market",5); road("Civic Centre","Central Crossing",3);
        road("West Clinic","Civic Centre",4); road("Central Crossing","River District",5); road("East Market","River District",3);
        road("West Clinic","North Ward",6); road("West Clinic","Central Crossing",5);
    }
    void toggleRiverRoad() {
        auto exists = std::find(blocked.begin(), blocked.end(), std::make_pair(std::string("East Market"), std::string("River District")));
        if (exists == blocked.end()) blocked.push_back({"East Market","River District"}); else blocked.erase(exists);
    }
    std::pair<int,std::vector<std::string>> shortest(const std::string& from, const std::string& to) const {
        using Entry = std::pair<int,std::string>;
        std::map<std::string,int> dist; std::map<std::string,std::string> prev;
        for (const auto& node : edges) dist[node.first] = 1000000;
        if (!dist.count(from) || !dist.count(to)) return {1000000,{}};
        dist[from] = 0; std::vector<Entry> pending{{0,from}};
        while (!pending.empty()) {
            std::sort(pending.begin(), pending.end(), std::greater<Entry>());
            auto [cost,node] = pending.back(); pending.pop_back(); if (cost != dist[node]) continue; if (node == to) break;
            for (const auto& [next,weight] : edges.at(node)) {
                auto ends = std::minmax(node,next);
                std::pair<std::string,std::string> edge{ends.first,ends.second};
                if (std::find(blocked.begin(),blocked.end(),edge) != blocked.end()) continue;
                if (cost + weight < dist[next]) { dist[next] = cost + weight; prev[next] = node; pending.push_back({dist[next],next}); }
            }
        }
        if (dist[to] >= 1000000) return {dist[to],{}};
        std::vector<std::string> path; for (std::string at=to;;at=prev[at]) { path.push_back(at); if(at==from) break; }
        std::reverse(path.begin(),path.end()); return {dist[to],path};
    }
};

std::mutex stateMutex;
std::vector<std::unique_ptr<Incident>> incidents;
std::vector<std::unique_ptr<Resource>> resources;
CityGraph city;
std::atomic<int> nextId{5}, simulationPick{0};

std::unique_ptr<Incident> makeIncident(const std::string& type) {
    std::unique_ptr<Incident> item;
    if (type.find("flood") != std::string::npos || type.find("Flood") != std::string::npos) item = std::make_unique<Flood>();
    else if (type.find("fire") != std::string::npos || type.find("Fire") != std::string::npos) item = std::make_unique<Fire>();
    else if (type.find("Earthquake") != std::string::npos) item = std::make_unique<Earthquake>();
    else item = std::make_unique<GeneralIncident>();
    item->type = type; return item;
}
int riskScore(int severity, int people) { return std::min(99, severity * 21 + std::min(people, 40) + 5); }
std::unique_ptr<Incident> addIncident(const std::string& type, const std::string& location, int people, int severity) {
    auto item = makeIncident(type); item->id = "INC-" + std::to_string(nextId++); item->location = location;
    item->people = std::max(1, std::min(people, 10000)); item->severity = std::max(1, std::min(severity, 3)); item->score = riskScore(item->severity,item->people);
    return item;
}
void seedData() {
    auto a=addIncident("Structure fire","East Market",18,3); a->score=94; incidents.push_back(std::move(a));
    auto b=addIncident("Flash flood","Central Crossing",32,3); b->score=88; incidents.push_back(std::move(b));
    auto c=addIncident("Road collision","North Ward",4,2); c->score=67; incidents.push_back(std::move(c));
    auto d=addIncident("Medical assistance","West Clinic",1,1); d->score=31; incidents.push_back(std::move(d));
    auto a1=std::make_unique<Ambulance>(); a1->name="Ambulance 03"; a1->type="ambulance"; a1->location="West Clinic"; resources.push_back(std::move(a1));
    auto f1=std::make_unique<FireTruck>(); f1->name="Fire truck 02"; f1->type="fire"; f1->location="North Ward"; resources.push_back(std::move(f1));
    auto b1=std::make_unique<RescueBoat>(); b1->name="Rescue boat 01"; b1->type="boat"; b1->location="River District"; resources.push_back(std::move(b1));
    auto m1=std::make_unique<MedicalTeam>(); m1->name="Medical team 01"; m1->type="medical"; m1->location="Civic Centre"; resources.push_back(std::move(m1));
}
std::string stateJson() {
    std::vector<const Incident*> ordered; for (const auto& i : incidents) ordered.push_back(i.get());
    std::sort(ordered.begin(),ordered.end(),[](auto a,auto b){return *b < *a;});
    std::ostringstream out; out << "{\"incidents\":[";
    for(size_t i=0;i<ordered.size();++i){if(i)out<<',';out<<ordered[i]->json();}
    out << "],\"routes\":[";
    auto route=city.shortest("North Ward","East Market");
    for(size_t i=0;i<route.second.size();++i){if(i)out<<',';out<<'\"'<<escapeJson(route.second[i])<<'\"';}
    out << "]}"; return out.str();
}

std::string readFile(const std::string& name) {
    std::filesystem::path path = std::filesystem::weakly_canonical(std::filesystem::path(".") / name);
    std::filesystem::path root = std::filesystem::weakly_canonical(".");
    if(path.string().compare(0,root.string().size(),root.string())!=0) return "";
    std::ifstream in(path,std::ios::binary); if(!in)return ""; std::ostringstream data; data<<in.rdbuf(); return data.str();
}
void respond(SOCKET client,int status,const std::string& type,const std::string& body) {
    std::string phrase=status==200?"OK":status==400?"Bad Request":status==404?"Not Found":"Internal Server Error";
    std::ostringstream head; head<<"HTTP/1.1 "<<status<<' '<<phrase<<"\r\nContent-Type: "<<type<<"\r\nContent-Length: "<<body.size()<<"\r\nAccess-Control-Allow-Origin: *\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n";
    std::string packet=head.str()+body; size_t sent=0; while(sent<packet.size()){int n=send(client,packet.data()+sent,static_cast<int>(packet.size()-sent),0);if(n<=0)break;sent+=n;}
}
void handleClient(SOCKET client) {
    std::string request; char buffer[4096]; int contentLength=0;
    while(request.find("\r\n\r\n")==std::string::npos && request.size()<65536){int n=recv(client,buffer,sizeof(buffer),0);if(n<=0){closesocket(client);return;}request.append(buffer,n);}
    auto headerEnd=request.find("\r\n\r\n"); if(headerEnd==std::string::npos){respond(client,400,"text/plain","Invalid request");closesocket(client);return;}
    std::string headers=request.substr(0,headerEnd); std::smatch match;
    if(std::regex_search(headers,match,std::regex("Content-Length:\\s*(\\d+)",std::regex::icase))) contentLength=std::stoi(match[1].str());
    while(request.size()-headerEnd-4<static_cast<size_t>(contentLength)){int n=recv(client,buffer,sizeof(buffer),0);if(n<=0)break;request.append(buffer,n);}
    std::istringstream first(request.substr(0,request.find("\r\n")));std::string method,path,version;first>>method>>path>>version;
    std::string body=request.substr(headerEnd+4,contentLength);
    if(method=="OPTIONS"){respond(client,200,"text/plain","");}
    else if(method=="GET"&&path=="/api/state"){std::lock_guard<std::mutex> lock(stateMutex);respond(client,200,"application/json; charset=utf-8",stateJson());}
    else if(method=="POST"&&path=="/api/incidents"){
        auto type=jsonString(body,"type"), location=jsonString(body,"location"); int people=jsonInt(body,"people",1),severity=jsonInt(body,"severity",1);
        if(type.empty()||location.empty()){respond(client,400,"application/json","{\"error\":\"Type and location are required.\"}");}
        else {std::lock_guard<std::mutex> lock(stateMutex);auto item=addIncident(type,location,people,severity);auto result=item->json();incidents.push_back(std::move(item));respond(client,200,"application/json; charset=utf-8","{\"incident\":"+result+"}");}
    }
    else if(method=="POST"&&path=="/api/simulate"){
        static const std::vector<std::string> types={"Flash flood","Structure fire","Earthquake damage","Road collision"};
        static const std::vector<std::string> places={"East Market","North Ward","Central Crossing","West Clinic"};
        int n=simulationPick++%4;std::lock_guard<std::mutex> lock(stateMutex);auto item=addIncident(types[n],places[(n+1)%4],8+n*4,3-(n%2));auto result=item->json();incidents.push_back(std::move(item));respond(client,200,"application/json; charset=utf-8","{\"incident\":"+result+"}");
    }
    else if(method=="POST"&&path=="/api/roads/block"){
        std::lock_guard<std::mutex> lock(stateMutex);city.toggleRiverRoad();auto route=city.shortest("North Ward","River District");
        std::ostringstream out;out<<"{\"message\":\"Road network updated. Alternate route length: "<<route.first<<" km.\",\"route\":[";
        for(size_t i=0;i<route.second.size();++i){if(i)out<<',';out<<'\"'<<escapeJson(route.second[i])<<'\"';}out<<"]}";respond(client,200,"application/json; charset=utf-8",out.str());
    }
    else if(method=="GET"){
        if(path=="/")path="/index.html";
        std::string name=path.substr(1),type="text/plain; charset=utf-8";
        if(name.find('/')!=std::string::npos){respond(client,404,"text/plain","Not found");}
        else {if(name.size()>=5&&name.substr(name.size()-5)==".html")type="text/html; charset=utf-8";else if(name.size()>=4&&name.substr(name.size()-4)==".css")type="text/css; charset=utf-8";else if(name.size()>=3&&name.substr(name.size()-3)==".js")type="text/javascript; charset=utf-8";
            auto file=readFile(name);if(file.empty())respond(client,404,"text/plain","Not found");else respond(client,200,type,file);}
    }
    else respond(client,404,"application/json","{\"error\":\"Not found\"}");
    closesocket(client);
}
}

int main() {
    seedData(); WSADATA data{}; if(WSAStartup(MAKEWORD(2,2),&data)!=0){std::cerr<<"Winsock initialization failed.\n";return 1;}
    SOCKET server=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(server==INVALID_SOCKET){std::cerr<<"Could not create the local server socket.\n";WSACleanup();return 1;}
    sockaddr_in address{};address.sin_family=AF_INET;address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);address.sin_port=htons(8080);
    if(bind(server,reinterpret_cast<sockaddr*>(&address),sizeof(address))==SOCKET_ERROR||listen(server,SOMAXCONN)==SOCKET_ERROR){std::cerr<<"Could not listen on 127.0.0.1:8080. Close another app using port 8080 and retry.\n";closesocket(server);WSACleanup();return 1;}
    std::cout<<"Beacon demo running at http://127.0.0.1:8080\nPress Ctrl+C to stop.\n";
    while(true){SOCKET client=accept(server,nullptr,nullptr);if(client==INVALID_SOCKET)continue;std::thread(handleClient,client).detach();}
    closesocket(server);WSACleanup();return 0;
}

