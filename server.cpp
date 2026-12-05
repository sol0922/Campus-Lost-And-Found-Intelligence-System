#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <winsock2.h>
#include <ws2tcpip.h>

#pragma comment(lib, "ws2_32.lib")

using namespace std;

const string STATE_FILE = "lost_found_state.json";

string readFile(const string& path) {
    ifstream in(path, ios::in | ios::binary);
    if (!in.is_open()) return "";
    ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

void writeFile(const string& path, const string& content) {
    ofstream out(path, ios::out | ios::binary | ios::trunc);
    if (out.is_open()) {
        out.write(content.c_str(), content.size());
        out.close();
    }
}

void ensureStateFile() {
    ifstream check(STATE_FILE);
    if (!check.good()) {
        writeFile(STATE_FILE, "{\n  \"nextId\": 101,\n  \"items\": [],\n  \"claimQueue\": []\n}\n");
    }
}

void sendResponse(SOCKET client, int statusCode, const string& statusText,
                 const string& contentType, const string& body) {
    ostringstream res;
    res << "HTTP/1.1 " << statusCode << " " << statusText << "\r\n";
    res << "Content-Type: " << contentType << "\r\n";
    res << "Content-Length: " << body.size() << "\r\n";
    res << "Cache-Control: no-store\r\n";
    res << "Connection: close\r\n\r\n";
    res << body;

    string raw = res.str();
    send(client, raw.c_str(), (int)raw.size(), 0);
}

int main() {
    ensureStateFile();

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

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(8080);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    if (bind(serverSocket, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
        cerr << "Bind failed. Port 8080 may already be in use.\n";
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

    cout << "C++ Backend Server running at http://localhost:8080\n";
    cout << "Saving data to " << STATE_FILE << "\n";

    while (true) {
        SOCKET client = accept(serverSocket, nullptr, nullptr);
        if (client == INVALID_SOCKET) continue;

        string buffer;
        char temp[4096];
        int bytesReceived;

        while ((bytesReceived = recv(client, temp, sizeof(temp), 0)) > 0) {
            buffer.append(temp, bytesReceived);
            size_t headerEnd = buffer.find("\r\n\r\n");
            if (headerEnd != string::npos) {
                string headers = buffer.substr(0, headerEnd);
                size_t clPos = headers.find("Content-Length:");
                int contentLength = 0;
                if (clPos != string::npos) {
                    contentLength = stoi(headers.substr(clPos + 15));
                }
                size_t bodyStart = headerEnd + 4;
                if ((int)(buffer.size() - bodyStart) >= contentLength) {
                    break;
                }
            }
        }

        size_t headerEnd = buffer.find("\r\n\r\n");
        if (headerEnd != string::npos) {
            string requestLine = buffer.substr(0, buffer.find("\r\n"));
            string body = buffer.substr(headerEnd + 4);

            string method, path;
            istringstream rl(requestLine);
            rl >> method >> path;

            size_t qPos = path.find('?');
            if (qPos != string::npos) path = path.substr(0, qPos);

            if (method == "GET" && (path == "/" || path == "/index.html")) {
                string html = readFile("index.html");
                if (html.empty()) {
                    sendResponse(client, 404, "Not Found", "text/plain", "index.html not found");
                } else {
                    sendResponse(client, 200, "OK", "text/html; charset=utf-8", html);
                }
            } else if (method == "GET" && path == "/api/state") {
                string jsonData = readFile(STATE_FILE);
                sendResponse(client, 200, "OK", "application/json; charset=utf-8", jsonData);
            } else if (method == "POST" && path == "/api/state") {
                if (!body.empty() && body.front() == '{') {
                    writeFile(STATE_FILE, body);
                    sendResponse(client, 200, "OK", "application/json; charset=utf-8", "{\"ok\":true}");
                } else {
                    sendResponse(client, 400, "Bad Request", "application/json; charset=utf-8", "{\"ok\":false}");
                }
            } else {
                sendResponse(client, 404, "Not Found", "text/plain", "Not Found");
            }
        }

        closesocket(client);
    }

    closesocket(serverSocket);
    WSACleanup();
    return 0;
}