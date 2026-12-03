#define _WIN32_WINNT 0x0501
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <ctime>
#include <cstdlib>

#pragma comment(lib, "ws2_32.lib")

using namespace std;

template <typename T>
string toStr(const T& val) {
    ostringstream oss;
    oss << val;
    return oss.str();
}

string escapeJson(const string& s) {
    string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '"') out += "\\\"";
        else if (s[i] == '\\') out += "\\\\";
        else if (s[i] == '\n') out += " ";
        else if (s[i] == '\r') continue;
        else out += s[i];
    }
    return out;
}

string urlDecode(const string& str) {
    string ret;
    for (size_t i = 0; i < str.length(); i++) {
        if (str[i] == '%' && i + 2 < str.length()) {
            string hex = str.substr(i + 1, 2);
            char ch = static_cast<char>(strtol(hex.c_str(), NULL, 16));
            ret += ch;
            i += 2;
        } else if (str[i] == '+') {
            ret += ' ';
        } else {
            ret += str[i];
        }
    }
    return ret;
}

string getQueryParam(const string& query, const string& key) {
    string search = key + "=";
    size_t pos = query.find(search);
    if (pos == string::npos) return "";
    size_t start = pos + search.length();
    size_t end = query.find('&', start);
    string val = (end == string::npos) ? query.substr(start) : query.substr(start, end - start);
    return urlDecode(val);
}

struct LogItem {
    string time;
    string level;
    string message;
};

class JunctionBackend {
private:
    string operatorId;
    string zoneSector;
    bool authenticated;

    string ambulanceId;
    string caseId;
    int greenLane;
    bool ambulanceActive;
    int ambulanceLane;
    double distanceMeters;
    bool inCloseRadar350cm;
    bool alert800mActive;
    bool caseVerified;
    string nextJunctionTarget;
    string lastForwardStatus;
    vector<LogItem> logs;

    string currentTimeStr() {
        time_t now = time(0);
        struct tm* t = localtime(&now);
        char buf[16];
        sprintf(buf, "%02d:%02d:%02d", t->tm_hour, t->tm_min, t->tm_sec);
        return string(buf);
    }

    string laneLabel(int lane) const {
        switch (lane) {
            case 1: return "Lane 1 (North)";
            case 2: return "Lane 2 (East)";
            case 3: return "Lane 3 (South)";
            case 4: return "Lane 4 (West)";
            default: return "Unknown Lane";
        }
    }

public:
    JunctionBackend() {
        operatorId = "OFFICER-ALEX";
        zoneSector = "Junction 4 Arterial (Central)";
        authenticated = false;

        ambulanceId = "AMB-101";
        caseId = "CASE-9042-CARDIAC";
        greenLane = 1;
        ambulanceActive = false;
        ambulanceLane = 1;
        distanceMeters = 1200.0;
        inCloseRadar350cm = false;
        alert800mActive = false;
        caseVerified = false;
        nextJunctionTarget = "Junction 5 — North Corridor (City General Hospital)";
        lastForwardStatus = "";
        addLog("C++ Backend initialized. Lane 1 GREEN; Lanes 2, 3, 4 RED.", "info");
    }

    void addLog(const string& msg, const string& level = "info") {
        LogItem item;
        item.time = currentTimeStr();
        item.level = level;
        item.message = msg;
        logs.push_back(item);
        if (logs.size() > 50) {
            logs.erase(logs.begin());
        }
        cout << "[" << item.time << "] [" << level << "] " << msg << endl;
    }

    bool loginOperator(const string& opId, const string& sector, const string& accessKey, string& errOut) {
        if (opId.empty() || accessKey.empty()) {
            errOut = "Operator ID and Access Key are required.";
            return false;
        }
        operatorId = opId;
        if (!sector.empty()) zoneSector = sector;
        authenticated = true;
        addLog("LOGIN AUTHENTICATED: " + operatorId + " connected to " + zoneSector + ".", "info");
        return true;
    }

    void logoutOperator() {
        addLog("LOGOUT: " + operatorId + " signed out of " + zoneSector + ".", "warn");
        authenticated = false;
    }

    void updateRadarTelemetry(int lane, double distMeters, bool is350cmRadar, const string& dest) {
        if (lane >= 1 && lane <= 4) ambulanceLane = lane;
        if (!dest.empty()) nextJunctionTarget = dest;

        ambulanceActive = true;
        distanceMeters = distMeters;

        if (distanceMeters <= 800.0 && !alert800mActive) {
            alert800mActive = true;
            addLog("ALERT (800 m): " + ambulanceId + " arrived near 800m on " + laneLabel(ambulanceLane) + ". Verification required.", "warn");
        } else if (distanceMeters <= 800.0) {
            alert800mActive = true;
        }

        if (is350cmRadar || distanceMeters <= 3.5) {
            distanceMeters = 3.5;
            if (!inCloseRadar350cm) {
                addLog("RADAR BEEP (350 cm): " + ambulanceId + " reached close-range radar on " + laneLabel(ambulanceLane) + "!", "alert");
            }
            inCloseRadar350cm = true;
        } else {
            inCloseRadar350cm = false;
        }
    }

    void verifyCase() {
        if (!ambulanceActive) {
            addLog("Verification ignored: No ambulance in radar zone.", "warn");
            return;
        }
        caseVerified = true;
        addLog("CASE VERIFIED by " + operatorId + ": " + ambulanceId + " (" + caseId + ") on " + laneLabel(ambulanceLane) + ".", "info");
    }

    bool setLaneGreen(int targetLane, string& errorMsg) {
        if (targetLane < 1 || targetLane > 4) {
            errorMsg = "Invalid lane number.";
            return false;
        }

        if (ambulanceActive && targetLane == ambulanceLane && !caseVerified) {
            errorMsg = "BLOCKED: Verify ambulance case in Dashboard 2 before setting " + laneLabel(targetLane) + " to GREEN.";
            addLog(errorMsg, "alert");
            return false;
        }

        greenLane = targetLane;
        string others = "";
        for (int i = 1; i <= 4; ++i) {
            if (i != targetLane) {
                if (!others.empty()) others += ", ";
                others += "Lane " + toStr(i);
            }
        }
        addLog("SIGNAL OVERRIDE (" + operatorId + "): " + laneLabel(targetLane) + " set to GREEN. " + others + " automatically RED.", "info");
        return true;
    }

    void forwardNextJunctionAlert(const string& junction, const string& note) {
        if (!junction.empty()) nextJunctionTarget = junction;
        string t = currentTimeStr();
        lastForwardStatus = "Priority alert transmitted to " + nextJunctionTarget + " at " + t + ".";
        addLog("NEXT JUNCTION ALERT SENT -> " + nextJunctionTarget + " | Note: " + note, "info");
    }

    void dismissBanner() {
        alert800mActive = false;
    }

    void reset() {
        ambulanceActive = false;
        distanceMeters = 1200.0;
        inCloseRadar350cm = false;
        alert800mActive = false;
        caseVerified = false;
        lastForwardStatus = "";
        addLog("System reset to baseline (1200 m clear).", "info");
    }

    string toJson(bool actionOk = true, const string& errorMsg = "") const {
        ostringstream json;
        json << "{";
        json << "\"ok\":" << (actionOk ? "true" : "false") << ",";
        json << "\"error\":\"" << escapeJson(errorMsg) << "\",";
        json << "\"operatorId\":\"" << escapeJson(operatorId) << "\",";
        json << "\"zoneSector\":\"" << escapeJson(zoneSector) << "\",";
        json << "\"authenticated\":" << (authenticated ? "true" : "false") << ",";
        json << "\"ambulanceId\":\"" << escapeJson(ambulanceId) << "\",";
        json << "\"caseId\":\"" << escapeJson(caseId) << "\",";
        json << "\"greenLane\":" << greenLane << ",";
        json << "\"ambulanceActive\":" << (ambulanceActive ? "true" : "false") << ",";
        json << "\"ambulanceLane\":" << ambulanceLane << ",";
        json << "\"distanceMeters\":" << distanceMeters << ",";
        json << "\"inCloseRadar350cm\":" << (inCloseRadar350cm ? "true" : "false") << ",";
        json << "\"alert800mActive\":" << (alert800mActive ? "true" : "false") << ",";
        json << "\"caseVerified\":" << (caseVerified ? "true" : "false") << ",";
        json << "\"nextJunctionTarget\":\"" << escapeJson(nextJunctionTarget) << "\",";
        json << "\"lastForwardStatus\":\"" << escapeJson(lastForwardStatus) << "\",";

        json << "\"logs\":[";
        for (size_t i = 0; i < logs.size(); ++i) {
            if (i > 0) json << ",";
            json << "{";
            json << "\"time\":\"" << escapeJson(logs[i].time) << "\",";
            json << "\"level\":\"" << escapeJson(logs[i].level) << "\",";
            json << "\"message\":\"" << escapeJson(logs[i].message) << "\"";
            json << "}";
        }
        json << "]";
        json << "}";
        return json.str();
    }
};

string readFileContent(const string& filename) {
    ifstream file(filename.c_str(), ios::in | ios::binary);
    if (!file.is_open()) return "";
    ostringstream ss;
    ss << file.rdbuf();
    return ss.str();
}

void sendHttpResponse(SOCKET clientSocket, const string& status, const string& contentType, const string& body) {
    ostringstream res;
    res << "HTTP/1.1 " << status << "\r\n";
    res << "Content-Type: " << contentType << "; charset=UTF-8\r\n";
    res << "Access-Control-Allow-Origin: *\r\n";
    res << "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n";
    res << "Cache-Control: no-store\r\n";
    res << "Content-Length: " << body.size() << "\r\n";
    res << "Connection: close\r\n\r\n";
    res << body;

    string fullResponse = res.str();
    send(clientSocket, fullResponse.c_str(), (int)fullResponse.size(), 0);
}

int main() {
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        cerr << "WSAStartup failed.\n";
        return 1;
    }

    SOCKET serverSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (serverSocket == INVALID_SOCKET) {
        cerr << "Socket creation failed.\n";
        WSACleanup();
        return 1;
    }

    int opt = 1;
    setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR, (const char*)&opt, sizeof(opt));

    sockaddr_in serverAddr;
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_addr.s_addr = inet_addr("127.0.0.1");
    serverAddr.sin_port = htons(8080);

    if (bind(serverSocket, (SOCKADDR*)&serverAddr, sizeof(serverAddr)) == SOCKET_ERROR) {
        cerr << "Bind failed on 127.0.0.1:8080.\n";
        closesocket(serverSocket);
        WSACleanup();
        return 1;
    }

    if (listen(serverSocket, SOMAXCONN) == SOCKET_ERROR) {
        cerr << "Listen failed.\n";
        closesocket(serverSocket);
        WSACleanup();
        return 1;
    }

    JunctionBackend backend;

    cout << "==========================================================\n";
    cout << " MetroFlow C++ Backend Server Running on 127.0.0.1:8080\n";
    cout << " Open Login Page: http://127.0.0.1:8080\n";
    cout << "==========================================================\n\n";

    while (true) {
        SOCKET clientSocket = accept(serverSocket, NULL, NULL);
        if (clientSocket == INVALID_SOCKET) continue;

        char buffer[4096];
        int bytesReceived = recv(clientSocket, buffer, sizeof(buffer) - 1, 0);
        if (bytesReceived > 0) {
            buffer[bytesReceived] = '\0';
            string req(buffer);

            size_t firstSpace = req.find(' ');
            size_t secondSpace = (firstSpace != string::npos) ? req.find(' ', firstSpace + 1) : string::npos;

            if (firstSpace != string::npos && secondSpace != string::npos) {
                string fullTarget = req.substr(firstSpace + 1, secondSpace - firstSpace - 1);
                string path = fullTarget;
                string query = "";

                size_t qPos = fullTarget.find('?');
                if (qPos != string::npos) {
                    path = fullTarget.substr(0, qPos);
                    query = fullTarget.substr(qPos + 1);
                }

                if (path == "/" || path == "/index.html") {
                    string html = readFileContent("index.html");
                    if (html.empty()) {
                        sendHttpResponse(clientSocket, "404 Not Found", "text/html",
                            "<h2>index.html not found in current folder</h2>");
                    } else {
                        sendHttpResponse(clientSocket, "200 OK", "text/html", html);
                    }
                }
                else if (path == "/portal.html") {
                    string html = readFileContent("portal.html");
                    if (html.empty()) {
                        sendHttpResponse(clientSocket, "404 Not Found", "text/html",
                            "<h2>portal.html not found in current folder</h2>");
                    } else {
                        sendHttpResponse(clientSocket, "200 OK", "text/html", html);
                    }
                }
                else if (path == "/api/login") {
                    string opId = getQueryParam(query, "operatorId");
                    string sector = getQueryParam(query, "sector");
                    string key = getQueryParam(query, "key");
                    string err = "";
                    bool ok = backend.loginOperator(opId, sector, key, err);
                    sendHttpResponse(clientSocket, "200 OK", "application/json", backend.toJson(ok, err));
                }
                else if (path == "/api/logout") {
                    backend.logoutOperator();
                    sendHttpResponse(clientSocket, "200 OK", "application/json", backend.toJson(true));
                }
                else if (path == "/api/state") {
                    sendHttpResponse(clientSocket, "200 OK", "application/json", backend.toJson());
                }
                else if (path == "/api/action") {
                    string cmd = getQueryParam(query, "cmd");
                    bool ok = true;
                    string err = "";

                    if (cmd == "verify") {
                        backend.verifyCase();
                    }
                    else if (cmd == "green") {
                        int lane = atoi(getQueryParam(query, "lane").c_str());
                        ok = backend.setLaneGreen(lane, err);
                    }
                    else if (cmd == "sim800") {
                        int lane = atoi(getQueryParam(query, "lane").c_str());
                        string dest = getQueryParam(query, "dest");
                        backend.updateRadarTelemetry(lane, 800.0, false, dest);
                    }
                    else if (cmd == "sim350") {
                        int lane = atoi(getQueryParam(query, "lane").c_str());
                        string dest = getQueryParam(query, "dest");
                        backend.updateRadarTelemetry(lane, 3.5, true, dest);
                    }
                    else if (cmd == "step") {
                        int lane = atoi(getQueryParam(query, "lane").c_str());
                        double dist = atof(getQueryParam(query, "dist").c_str());
                        string dest = getQueryParam(query, "dest");
                        backend.updateRadarTelemetry(lane, dist, dist <= 3.5, dest);
                    }
                    else if (cmd == "next_junction") {
                        string dest = getQueryParam(query, "dest");
                        string note = getQueryParam(query, "note");
                        backend.forwardNextJunctionAlert(dest, note);
                    }
                    else if (cmd == "dismiss_banner") {
                        backend.dismissBanner();
                    }
                    else if (cmd == "reset") {
                        backend.reset();
                    }

                    sendHttpResponse(clientSocket, "200 OK", "application/json", backend.toJson(ok, err));
                }
                else {
                    sendHttpResponse(clientSocket, "404 Not Found", "text/plain", "Not Found");
                }
            }
        }
        closesocket(clientSocket);
    }

    closesocket(serverSocket);
    WSACleanup();
    return 0;
}