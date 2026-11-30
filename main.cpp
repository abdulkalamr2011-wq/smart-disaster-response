#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <ctime>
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
    std::string id, type, location, resourceKey, assignedUnit;
    int people = 1, severity = 1, score = 0, responseMinutes = 0;
    double lat = 13.1147, lon = 80.1098;
    bool resolved = false;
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
    double lat = 13.1147, lon = 80.1098;
    bool available = true;
    virtual ~Resource() = default;
    virtual int estimateTime(double distanceKm) const = 0;
};
struct Ambulance final : Resource { int estimateTime(double d) const override { return static_cast<int>(std::ceil(4 + d * 2.0)); } };
struct FireTruck final : Resource { int estimateTime(double d) const override { return static_cast<int>(std::ceil(6 + d * 2.6)); } };
struct RescueBoat final : Resource { int estimateTime(double d) const override { return static_cast<int>(std::ceil(8 + d * 3.0)); } };
struct MedicalTeam final : Resource { int estimateTime(double d) const override { return static_cast<int>(std::ceil(5 + d * 1.8)); } };

std::string escapeJson(const std::string& value) {
    std::string out;
    for (unsigned char c : value) {
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += " ";
        else if (c == '\t') out += "\\t";
        else out.push_back(static_cast<char>(c));
    }
    return out;
}
std::string Incident::json() const {
    std::ostringstream out;
    out << "{\"id\":\"" << escapeJson(id) << "\",\"type\":\"" << escapeJson(type)
        << "\",\"location\":\"" << escapeJson(location) << "\",\"people\":" << people
        << ",\"severity\":" << severity << ",\"score\":" << score << ",\"lat\":" << lat
        << ",\"lon\":" << lon << ",\"resolved\":" << (resolved ? "true" : "false")
        << ",\"resourceKey\":\"" << escapeJson(resourceKey) << "\",\"assignedUnit\":\""
        << escapeJson(assignedUnit) << "\",\"responseMinutes\":" << responseMinutes << "}";
    return out.str();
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
double jsonNumber(const std::string& body, const std::string& key, double fallback) {
    std::smatch match;
    if (!std::regex_search(body, match, std::regex("\\\"" + key + "\\\"\\s*:\\s*(-?\\d+(?:\\.\\d+)?)"))) return fallback;
    try { return std::stod(match[1].str()); } catch (...) { return fallback; }
}
int jsonInt(const std::string& body, const std::string& key, int fallback) {
    return static_cast<int>(jsonNumber(body, key, fallback));
}

class CityGraph {
    std::map<std::string, std::vector<std::pair<std::string, int>>> edges;
    std::vector<std::pair<std::string, std::string>> blocked;
public:
    CityGraph() {
        auto road = [&](const std::string& a, const std::string& b, int km) { edges[a].push_back({b,km}); edges[b].push_back({a,km}); };
        road("Avadi Railway Station", "Avadi Town Centre", 2);
        road("Avadi Railway Station", "Avadi Bus Terminus", 3);
        road("Avadi Town Centre", "Avadi Bus Terminus", 2);
        road("Avadi Town Centre", "HVF Estate", 3);
        road("Avadi Town Centre", "Kamaraj Nagar", 3);
        road("Kamaraj Nagar", "Paruthipattu Lake", 2);
        road("Avadi Town Centre", "Thirumullaivoyal", 3);
        road("Avadi Bus Terminus", "HVF Estate", 4);
        road("Paruthipattu Lake", "Thirumullaivoyal", 5);
    }
    void toggleMainRoad() {
        auto edge = std::make_pair(std::string("Avadi Railway Station"), std::string("Avadi Town Centre"));
        auto found = std::find(blocked.begin(), blocked.end(), edge);
        if (found == blocked.end()) blocked.push_back(edge); else blocked.erase(found);
    }
    bool mainRoadBlocked() const {
        return std::find(blocked.begin(), blocked.end(), std::make_pair(std::string("Avadi Railway Station"), std::string("Avadi Town Centre"))) != blocked.end();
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
                auto ends = std::minmax(node,next); std::pair<std::string,std::string> edge{ends.first,ends.second};
                if (std::find(blocked.begin(),blocked.end(),edge) != blocked.end()) continue;
                if (cost + weight < dist[next]) { dist[next] = cost + weight; prev[next] = node; pending.push_back({dist[next],next}); }
            }
        }
        if (dist[to] >= 1000000) return {dist[to],{}};
        std::vector<std::string> path; for (std::string at=to;;at=prev[at]) { path.push_back(at); if(at==from) break; }
        std::reverse(path.begin(),path.end()); return {dist[to],path};
    }
};

struct Activity { std::string time, message, tone; };
std::mutex stateMutex;
std::vector<std::unique_ptr<Incident>> incidents;
std::vector<std::unique_ptr<Resource>> resources;
std::vector<Activity> activities;
std::vector<int> responseTimes{11,9,10,7,8,6};
const std::map<std::string,std::pair<double,double>> areaLocations={
    {"Avadi Town Centre",{13.1147,80.1098}}, {"Avadi Railway Station",{13.1182,80.1016}},
    {"Avadi Bus Terminus",{13.1193,80.0943}}, {"HVF Estate",{13.1306,80.1107}},
    {"Paruthipattu Lake",{13.1070,80.1060}}, {"Kamaraj Nagar",{13.1028,80.1062}},
    {"Thirumullaivoyal",{13.1260,80.1230}}
};
CityGraph city;
std::atomic<int> nextId{5}, simulationPick{0};

std::string localTime() {
    std::time_t now = std::time(nullptr); std::tm local{};
    if (const std::tm* value = std::localtime(&now)) local = *value;
    char buffer[16]{}; std::strftime(buffer,sizeof(buffer),"%H:%M:%S",&local); return buffer;
}
void logActivity(const std::string& message, const std::string& tone = "") {
    activities.insert(activities.begin(), Activity{localTime(),message,tone}); if (activities.size() > 12) activities.pop_back();
}
std::string resourceLabel(const std::string& key) {
    if(key=="fire")return "Fire trucks"; if(key=="boat")return "Rescue boats"; if(key=="medical")return "Medical teams"; return "Ambulances";
}
std::unique_ptr<Resource> makeResource(const std::string& key, const std::string& name, const std::string& location, double lat, double lon) {
    std::unique_ptr<Resource> unit;
    if(key=="fire")unit=std::make_unique<FireTruck>(); else if(key=="boat")unit=std::make_unique<RescueBoat>(); else if(key=="medical")unit=std::make_unique<MedicalTeam>(); else unit=std::make_unique<Ambulance>();
    unit->name=name; unit->type=key; unit->location=location; unit->lat=lat; unit->lon=lon; return unit;
}
std::string requiredResource(const std::string& type) {
    if(type.find("flood")!=std::string::npos || type.find("Flood")!=std::string::npos)return "boat";
    if(type.find("fire")!=std::string::npos || type.find("Fire")!=std::string::npos)return "fire";
    if(type.find("medical")!=std::string::npos || type.find("Medical")!=std::string::npos)return "medical";
    return "ambulance";
}
double distanceKm(double lat1,double lon1,double lat2,double lon2) {
    constexpr double earth=6371.0, pi=3.14159265358979323846;
    const double r1=lat1*pi/180.0,r2=lat2*pi/180.0, dlat=(lat2-lat1)*pi/180.0,dlon=(lon2-lon1)*pi/180.0;
    const double a=std::sin(dlat/2)*std::sin(dlat/2)+std::cos(r1)*std::cos(r2)*std::sin(dlon/2)*std::sin(dlon/2);
    return earth*2*std::atan2(std::sqrt(a),std::sqrt(1-a));
}
std::string makeAndDispatch(const std::string& type,const std::string& location,int people,int severity,double lat,double lon) {
    const auto key=requiredResource(type);
    std::unique_ptr<Incident> item;
    if(key=="boat")item=std::make_unique<Flood>(); else if(key=="fire")item=std::make_unique<Fire>();
    else if(type.find("Earthquake")!=std::string::npos)item=std::make_unique<Earthquake>(); else item=std::make_unique<GeneralIncident>();
    item->id="INC-"+std::to_string(nextId++); item->type=type; item->location=location;
    item->people=std::max(1,std::min(people,10000)); item->severity=std::max(1,std::min(severity,3));
    item->score=std::min(99,item->severity*21+std::min(item->people,40)+5); item->lat=lat; item->lon=lon; item->resourceKey=key;
    Resource* nearest=nullptr; double nearestDistance=1e9;
    for(const auto& unit:resources)if(unit->available&&unit->type==key){double d=distanceKm(lat,lon,unit->lat,unit->lon);if(d<nearestDistance){nearest=unit.get();nearestDistance=d;}}
    if(nearest){nearest->available=false; item->assignedUnit=nearest->name; item->responseMinutes=nearest->estimateTime(nearestDistance); logActivity(nearest->name+" dispatched to "+location+" · risk "+std::to_string(item->score));}
    else {item->resourceKey="";logActivity("Incident at "+location+" queued · no "+resourceLabel(key)+" available","amber");}
    auto json=item->json(); incidents.push_back(std::move(item)); return json;
}
void seedData() {
    auto add=[&](std::string key,std::string name,std::string area,double lat,double lon,bool free){auto u=makeResource(key,name,area,lat,lon);u->available=free;resources.push_back(std::move(u));};
    add("ambulance","Ambulance 01","Avadi Railway Station",13.1182,80.1016,false); add("ambulance","Ambulance 02","Avadi Town Centre",13.1147,80.1098,false);
    add("ambulance","Ambulance 03","Avadi Railway Station",13.1182,80.1016,false); add("ambulance","Ambulance 04","Kamaraj Nagar",13.1028,80.1062,true);
    add("ambulance","Ambulance 05","HVF Estate",13.1306,80.1107,true); add("ambulance","Ambulance 06","Avadi Bus Terminus",13.1193,80.0943,true);
    add("fire","Fire truck 01","HVF Estate",13.1306,80.1107,false); add("fire","Fire truck 02","HVF Estate",13.1306,80.1107,false);
    add("fire","Fire truck 03","Avadi Town Centre",13.1147,80.1098,true); add("fire","Fire truck 04","Avadi Bus Terminus",13.1193,80.0943,true);
    add("boat","Rescue boat 01","Paruthipattu Lake",13.1070,80.1060,false); add("boat","Rescue boat 02","Paruthipattu Lake",13.1070,80.1060,true);
    add("medical","Medical team 01","HVF Estate",13.1306,80.1107,false); add("medical","Medical team 02","Kamaraj Nagar",13.1028,80.1062,false);
    add("medical","Medical team 03","Avadi Town Centre",13.1147,80.1098,true); add("medical","Medical team 04","Avadi Railway Station",13.1182,80.1016,true);
    add("medical","Medical team 05","Thirumullaivoyal",13.1260,80.1230,true);
    auto seed=[&](std::string id,std::string type,std::string location,int people,int severity,int score,double lat,double lon,std::string key,std::string unit,int mins){auto x=makeAndDispatch(type,location,people,severity,lat,lon);(void)x;auto& i=*incidents.back();i.id=id;i.score=score;i.resourceKey=key;i.assignedUnit=unit;i.responseMinutes=mins;};
    seed("INC-1","Structure fire","Avadi Bus Terminus",18,3,94,13.1193,80.0943,"fire","Fire truck 02",12);
    seed("INC-2","Flash flood","Paruthipattu Lake",32,3,88,13.1070,80.1060,"boat","Rescue boat 01",13);
    seed("INC-3","Road collision","Avadi Railway Station",4,2,67,13.1182,80.1016,"ambulance","Ambulance 03",8);
    seed("INC-4","Medical assistance","HVF Estate",1,1,31,13.1306,80.1107,"medical","Medical team 01",7);
    activities.clear(); logActivity("Fire truck 02 dispatched to Avadi Bus Terminus · shortest path planned");
    logActivity("Avadi Main Road checked · no active closure","amber"); logActivity("Rescue boat 01 assigned near Paruthipattu Lake","blue");
    // Starting sample counts mirror 9 available units from a 17-unit demo pool.
    for(auto& unit:resources) unit->available=true;
    for(const auto& name:std::vector<std::string>{"Ambulance 01","Ambulance 02","Ambulance 03","Fire truck 01","Fire truck 02","Rescue boat 01","Medical team 01","Medical team 02"})
        for(auto& unit:resources)if(unit->name==name)unit->available=false;
}
std::string stateJson() {
    std::vector<const Incident*> ordered; for(const auto& i:incidents)ordered.push_back(i.get());
    std::sort(ordered.begin(),ordered.end(),[](auto a,auto b){if(a->resolved!=b->resolved)return !a->resolved;return *b<*a;});
    std::ostringstream out; out<<"{\"version\":2,\"incidents\":[";
    for(size_t i=0;i<ordered.size();++i){if(i)out<<',';out<<ordered[i]->json();}
    struct Group{const char* key;const char* name;const char* icon;const char* tone;};
    const Group groups[]={{"ambulance","Ambulances","✚",""},{"fire","Fire trucks","♨","orange"},{"boat","Rescue boats","⌁","blue"},{"medical","Medical teams","◇","purple"}};
    out<<"],\"resources\":[";
    for(size_t g=0;g<4;++g){if(g)out<<',';int total=0,available=0;for(const auto& u:resources)if(u->type==groups[g].key){++total;if(u->available)++available;}
        out<<"{\"key\":\""<<groups[g].key<<"\",\"name\":\""<<groups[g].name<<"\",\"icon\":\""<<groups[g].icon<<"\",\"tone\":\""<<groups[g].tone<<"\",\"available\":"<<available<<",\"total\":"<<total<<"}";}
    out<<"],\"routes\":[";
    bool firstRoute=true;
    for(const auto& incident:incidents)if(!incident->resolved&&!incident->assignedUnit.empty()){
        const Resource* unit=nullptr;for(const auto& candidate:resources)if(candidate->name==incident->assignedUnit){unit=candidate.get();break;}
        if(!unit)continue;auto route=city.shortest(unit->location,incident->location);if(route.second.empty())continue;
        if(!firstRoute)out<<',';firstRoute=false;out<<"{\"incidentId\":\""<<escapeJson(incident->id)<<"\",\"distanceKm\":"<<route.first<<",\"path\":[";
        for(size_t i=0;i<route.second.size();++i){if(i)out<<',';out<<'\"'<<escapeJson(route.second[i])<<'\"';}out<<"]}";
    }
    out<<"],\"blockedRoads\":[";
    if(city.mainRoadBlocked())out<<"{\"id\":\"avadi-main\",\"name\":\"Avadi Main Road\"}";
    out<<"],\"activities\":[";
    for(size_t i=0;i<activities.size();++i){if(i)out<<',';out<<"{\"time\":\""<<escapeJson(activities[i].time)<<"\",\"message\":\""<<escapeJson(activities[i].message)<<"\",\"tone\":\""<<escapeJson(activities[i].tone)<<"\"}";}
    out<<"],\"responseTimes\":[";for(size_t i=0;i<responseTimes.size();++i){if(i)out<<',';out<<responseTimes[i];}
    out<<"],\"nextId\":"<<nextId<<",\"simulationStep\":"<<simulationPick<<"}";return out.str();
}
std::string responseState() { return "{\"state\":"+stateJson()+"}"; }
std::string readFile(const std::string& name) {
    auto path=std::filesystem::weakly_canonical(std::filesystem::path(".")/name),root=std::filesystem::weakly_canonical(".");
    if(path.string().compare(0,root.string().size(),root.string())!=0)return "";
    std::ifstream in(path,std::ios::binary);if(!in)return "";std::ostringstream data;data<<in.rdbuf();return data.str();
}
void respond(SOCKET client,int status,const std::string& type,const std::string& body) {
    std::string phrase=status==200?"OK":status==400?"Bad Request":status==404?"Not Found":"Internal Server Error";
    std::ostringstream head;head<<"HTTP/1.1 "<<status<<' '<<phrase<<"\r\nContent-Type: "<<type<<"\r\nContent-Length: "<<body.size()<<"\r\nConnection: close\r\n\r\n";
    std::string packet=head.str()+body;size_t sent=0;while(sent<packet.size()){int n=send(client,packet.data()+sent,static_cast<int>(packet.size()-sent),0);if(n<=0)break;sent+=n;}
}
void handleClient(SOCKET client) {
    std::string request;char buffer[4096];int contentLength=0;
    while(request.find("\r\n\r\n")==std::string::npos&&request.size()<65536){int n=recv(client,buffer,sizeof(buffer),0);if(n<=0){closesocket(client);return;}request.append(buffer,n);}
    auto headerEnd=request.find("\r\n\r\n");if(headerEnd==std::string::npos){respond(client,400,"text/plain","Invalid request");closesocket(client);return;}
    std::smatch match;auto headers=request.substr(0,headerEnd);
    if(std::regex_search(headers,match,std::regex("Content-Length:\\s*(\\d+)",std::regex::icase)))contentLength=std::stoi(match[1].str());
    while(request.size()-headerEnd-4<static_cast<size_t>(contentLength)){int n=recv(client,buffer,sizeof(buffer),0);if(n<=0)break;request.append(buffer,n);}
    std::istringstream first(request.substr(0,request.find("\r\n")));std::string method,path,version;first>>method>>path>>version;
    std::string body=request.substr(headerEnd+4,contentLength);
    if(method=="GET"&&path=="/api/state"){std::lock_guard<std::mutex> lock(stateMutex);respond(client,200,"application/json; charset=utf-8",stateJson());}
    else if(method=="POST"&&path=="/api/incidents"){
        const auto type=jsonString(body,"type"),location=jsonString(body,"location");
        if(type.empty()||!areaLocations.count(location)){respond(client,400,"application/json","{\"error\":\"Choose a valid Avadi area and incident type.\"}");}
        else {std::lock_guard<std::mutex> lock(stateMutex);const auto point=areaLocations.at(location);makeAndDispatch(type,location,jsonInt(body,"people",1),jsonInt(body,"severity",1),point.first,point.second);respond(client,200,"application/json; charset=utf-8",responseState());}
    }
    else if(method=="POST"&&path=="/api/simulate"){
        static const std::vector<std::string> types={"Flash flood","Structure fire","Earthquake damage","Road collision","Medical assistance"};
        static const std::vector<std::string> places={"Avadi Town Centre","Avadi Railway Station","Avadi Bus Terminus","HVF Estate","Paruthipattu Lake","Kamaraj Nagar","Thirumullaivoyal"};
        static const double coords[][2]={{13.1147,80.1098},{13.1182,80.1016},{13.1193,80.0943},{13.1306,80.1107},{13.1070,80.1060},{13.1028,80.1062},{13.1260,80.1230}};
        int n=simulationPick++%static_cast<int>(types.size()),p=(n+simulationPick)%7;
        std::lock_guard<std::mutex> lock(stateMutex);makeAndDispatch(types[n],places[p],4+n*3,1+(n%3),coords[p][0],coords[p][1]);respond(client,200,"application/json; charset=utf-8",responseState());
    }
    else if(method=="POST"&&path=="/api/incidents/resolve"){
        auto id=jsonString(body,"id");std::lock_guard<std::mutex> lock(stateMutex);bool found=false;
        for(auto& item:incidents)if(item->id==id&&!item->resolved){item->resolved=true;found=true;if(!item->assignedUnit.empty()){for(auto& unit:resources)if(unit->name==item->assignedUnit){unit->available=true;break;}responseTimes.push_back(item->responseMinutes);if(responseTimes.size()>12)responseTimes.erase(responseTimes.begin());}logActivity(item->type+" at "+item->location+" marked resolved");break;}
        if(!found){respond(client,404,"application/json","{\"error\":\"Incident not found or already resolved.\"}");}
        else respond(client,200,"application/json; charset=utf-8",responseState());
    }
    else if(method=="POST"&&path=="/api/roads/block"){
        std::lock_guard<std::mutex> lock(stateMutex);city.toggleMainRoad();auto route=city.shortest("Avadi Railway Station","Paruthipattu Lake");
        logActivity(city.mainRoadBlocked()?"Avadi Main Road blocked · alternate routes recalculated":"Avadi Main Road reopened · route network updated","amber");
        auto state=responseState();(void)route;respond(client,200,"application/json; charset=utf-8",state);
    }
    else if(method=="GET"){
        if(path=="/")path="/index.html";std::string name=path.substr(1),type="text/plain; charset=utf-8";
        if(name.find('/')!=std::string::npos)respond(client,404,"text/plain","Not found");
        else {if(name.size()>=5&&name.substr(name.size()-5)==".html")type="text/html; charset=utf-8";else if(name.size()>=4&&name.substr(name.size()-4)==".css")type="text/css; charset=utf-8";else if(name.size()>=3&&name.substr(name.size()-3)==".js")type="text/javascript; charset=utf-8";
            auto file=readFile(name);if(file.empty())respond(client,404,"text/plain","Not found");else respond(client,200,type,file);}
    }
    else respond(client,404,"application/json","{\"error\":\"Not found\"}");
    closesocket(client);
}
}

int main() {
    seedData();WSADATA data{};if(WSAStartup(MAKEWORD(2,2),&data)!=0){std::cerr<<"Winsock initialization failed.\n";return 1;}
    SOCKET server=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(server==INVALID_SOCKET){std::cerr<<"Could not create the local server socket.\n";WSACleanup();return 1;}
    sockaddr_in address{};address.sin_family=AF_INET;address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);address.sin_port=htons(8080);
    if(bind(server,reinterpret_cast<sockaddr*>(&address),sizeof(address))==SOCKET_ERROR||listen(server,SOMAXCONN)==SOCKET_ERROR){std::cerr<<"Could not listen on 127.0.0.1:8080. Stop the other Beacon server and retry.\n";closesocket(server);WSACleanup();return 1;}
    std::cout<<"Beacon Avadi demo running at http://127.0.0.1:8080\nPress Ctrl+C to stop.\n"<<std::flush;
    while(true){SOCKET client=accept(server,nullptr,nullptr);if(client==INVALID_SOCKET)continue;std::thread(handleClient,client).detach();}
    closesocket(server);WSACleanup();return 0;
}

