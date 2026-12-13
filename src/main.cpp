#include <iostream>
#include <cstring>
#include <fstream>
#include <sstream>
#include <thread>
#include <condition_variable>
#include <algorithm>
#include <cctype>

#include "ApiHandler.h"
#include "InvertedIndex.h"
#include "Ollama.h"
#include "SearchSystem.h"
#include "ThreadPool.h"
#include "WebSocketSession.h"
#include <ixwebsocket/IXWebSocketServer.h>


// додано ifdef, оскільки моя ос windows, а компіляція й робота сервера буде на ubuntu (докер)
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <sys/socket.h>
#include <unistd.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#endif

#define PORT 8080
#define WS_PORT 8081

using namespace std;

void close_socket(int sock) {
#ifdef _WIN32
    closesocket(sock);
#else
    close(sock);
#endif
}

void closeWithBadRequest(int clientSocket) {
    const string response ="HTTP/1.1 400 Bad Request\r\nContent-Type: text/plain\r\n"
        "Content-Length: 11\r\nConnection: close\r\n\r\nBad Request";

    send(clientSocket,response.c_str(), static_cast<int>(response.size()),0);
    close_socket(clientSocket);
}

int main() {
    int serverSocket;
    struct sockaddr_in serverAddr;
    serverSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSocket == -1) {
        cerr << "Socket creation failed\n";
        return 1;
    }
    memset(&serverAddr, 0, sizeof(serverAddr));
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_addr.s_addr = htonl(INADDR_ANY);
    serverAddr.sin_port = htons(PORT);

    if (bind(serverSocket, (struct sockaddr *) &serverAddr, sizeof(serverAddr)) == -1) {
        cerr << "Bind failed" << endl;
        close_socket(serverSocket);
        return 1;
    }
    if (listen(serverSocket, 5) == -1) {
        cerr << "Listen failed\n";
        close_socket(serverSocket);
        return 1;
    }
    cout << "Server listening on port " << PORT << "...\n";
    
    
    SearchSystem searchSystem;
    ThreadPool threadPool(16); 

    ix::WebSocketServer server(WS_PORT, "0.0.0.0");
    if(!WebSocketSession::start(server, searchSystem, threadPool)){
        close_socket(serverSocket);
        return 1;
    }

    while (true) {
        struct sockaddr_in clientAddr;
        socklen_t clientAddrLen = sizeof(clientAddr);
        int clientSocket = accept(serverSocket, (struct sockaddr *) &clientAddr, &clientAddrLen);
        if (clientSocket == -1) {
            cerr << "Accept failed\n";
            continue;
        }
        cout << "Connection accepted from " << inet_ntoa(clientAddr.sin_addr) << ":" << ntohs(clientAddr.sin_port) <<endl;
        
        //хендлер запитів і відправка
        threadPool.add_task([clientSocket, &searchSystem](){
            char recv_buffer[4096];
            string buffer, line, method, target, protocol;
            size_t MAX_HEADER = 16 * 1024;
            size_t MAX_BODY = 10 * 1024 * 1024;

            while (true) {
                int received = recv(clientSocket, recv_buffer, sizeof(recv_buffer), 0);
                if (received == 0) {
                    cerr << "client disconnected\n";
                    close_socket(clientSocket);
                    return;
                }
                if (received < 0) {
                    cerr << "receive error\n";
                    close_socket(clientSocket);
                    return;
                }

                buffer.append(recv_buffer, received);

                while (true) {
                    size_t header_end = buffer.find("\r\n\r\n");

                    if (header_end == string::npos) {
                        if (buffer.size() > MAX_HEADER) {
                            closeWithBadRequest(clientSocket);
                            return;
                        }
                        break;
                    }

                    istringstream header_stream(buffer.substr(0, header_end));
                    if (!getline(header_stream, line)) {
                        closeWithBadRequest(clientSocket);
                        return;
                    }

                    if (!line.empty() && line.back() == '\r') line.pop_back();

                    istringstream request_line_stream(line);
                    request_line_stream >> method >> target >> protocol;

                    if (method.empty() || target.empty() || (protocol != "HTTP/1.0" && protocol != "HTTP/1.1")) {
                        closeWithBadRequest(clientSocket);
                        return;
                    }

                    size_t content_length = 0;
                    string header_line;
                    bool has_cont_length = false;
                    bool close_connection = false;
                    while (getline(header_stream, header_line)) {
                        if (!header_line.empty() && header_line.back() == '\r') header_line.pop_back();

                        size_t separator = header_line.find(':');
                        if (separator == string::npos) continue;

                        string name = header_line.substr(0, separator);
                        string value = header_line.substr(separator + 1);

                        transform(name.begin(), name.end(), name.begin(),
                            [](unsigned char c) { return static_cast<char>(tolower(c)); });

                        size_t value_start = value.find_first_not_of(" \t");
                        if (value_start != string::npos) value = value.substr(value_start);

                        if (name == "content-length") {
                            content_length = stoull(value);
                            has_cont_length = true;
                        }

                        if (name == "connection") {
                            transform(value.begin(), value.end(), value.begin(),
                                [](unsigned char c) { return static_cast<char>(tolower(c)); });
                            if (value.find("close") != string::npos) close_connection = true;
                        }
                    }
                    if (method == "POST" && !has_cont_length) {
                        closeWithBadRequest(clientSocket);
                        return;
                    }

                    if (content_length > MAX_BODY) {
                        closeWithBadRequest(clientSocket);
                        return;
                    }

                    size_t body_start = header_end + 4;
                    size_t request_size = body_start + content_length;

                    if (buffer.size() < request_size) break;
                    string request = buffer.substr(0, request_size);
                    buffer.erase(0, request_size);

                    ApiHandler apiHandler(searchSystem);
                    apiHandler.handle_request(clientSocket, request, close_connection);

                    if (close_connection) {
                        close_socket(clientSocket);
                        return;
                    }

                    if (buffer.empty())break;
                }
            }

            close_socket(clientSocket);
        });
    }

    close_socket(serverSocket);
    return 0;
}
