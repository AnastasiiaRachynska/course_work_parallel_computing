#include "ApiHandler.h"
#include <string>
#include <sstream>


ApiHandler::ApiHandler(SearchSystem& search_system) : engine(search_system) {}

string extract_body(string& request) {
    size_t position = request.find("\r\n\r\n");
    if (position != string::npos)
        return request.substr(position + 4);
    return "";
}

void ApiHandler::handle_request(int client_socket, string request, bool close_connection) {
    string first_line = request.substr(0, request.find("\r\n"));
    istringstream first_line_stream(first_line);
    string method, path;
    first_line_stream >> method >> path;
    
    if (method == "OPTIONS") {
        send_response(client_socket, json::object(), close_connection);
        return;
    }
    
    if (method == "GET" && path == "/api/health")
        send_response(client_socket, handle_health(), close_connection);
    
    else if (method == "POST" && path == "/api/index")
        send_response(client_socket, handle_index(extract_body(request)), close_connection);

    else if (method == "POST" && path == "/api/search")
        send_response(client_socket, handle_search(extract_body(request)), close_connection);
    
    else if (method == "GET" && path == "/api/stats")
        send_response(client_socket, handle_stats(), close_connection);

    else {
        status = "404 Not Found";
        send_response(client_socket, json{{"error", "Endpoint not found"}}, close_connection);
    }

}

void ApiHandler::send_response(int client_socket, json json_response, bool close_connection) {
    string body = json_response.dump(-1, ' ', false, json::error_handler_t::replace);

    string connection_value = "keep-alive";
    if(close_connection) connection_value = "close";

    string response = "HTTP/1.1 " + status + "\r\n"
        "Content-Type: application/json; charset=UTF-8\r\n"
        "Access-Control-Allow-Origin: http://localhost:8000\r\n"
        "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
        "Access-Control-Allow-Headers: Content-Type\r\n"
        "Content-Length: " + to_string(body.length()) + 
        "\r\nConnection: " + connection_value + "\r\n\r\n" + body;

    size_t sent = 0;
    while (sent < response.size()) {
        int result = send(client_socket, response.data() + sent, static_cast<int>(response.size() - sent), 0);
        if (result <= 0) return;
        sent += result;
    }
}

json ApiHandler::handle_health() {
    return {{"status", "OK"}, {"ollama", engine.ollama.is_working()}};
}

json ApiHandler::handle_index(string threads) {
    json request = json::parse(threads, nullptr, false);

    if (request.is_discarded()) {
        status = "400 Bad Request";
        return json{{"error", "Invalid JSON"}};
    }

    if (!request.contains("threads") || !request["threads"].is_number_integer()) {
        status = "400 Bad Request";
        return json{{"error", "Field 'threads' must be an integer"}};
    }
   
    int threads_num = request.value("threads", 8);
    InvertedIndex::StatsData raw_results = engine.index_dataset(threads_num);
    if (!raw_results.success){
        status = "500 Internal Server Error";
        return {{"error", "Failed to read a document during indexing"}};
    }
        
    return {{"status", "OK"}, {"documents_indexed", raw_results.docs_num}, {"time_ms", raw_results.build_time_ms}};
}

json ApiHandler::handle_search(string query) {
    json request = json::parse(query, nullptr, false);
    status = "400 Bad Request";
    
    if (request.is_discarded()) return json{{"error", "Invalid JSON"}};
    
    if (!request.is_object() || !request.contains("query") || !request["query"].is_string())
        return {{"error", "Field 'query' must be a string"}};

    if (!request.contains("mode") || request["mode"] != "keyword")
        return {{"error", "Field 'mode' must be a keyword"}};

    string search_query = request["query"];
    json results = engine.search(search_query);

    
    if(results.contains("error")) status = "500 Internal Server Error";
    else status = "200 OK";
    return results;
}

json ApiHandler::handle_stats() {
    InvertedIndex::StatsData stats = engine.get_stats();

    return {{"documents", stats.docs_num}, {"index_build_time_ms", stats.build_time_ms}, {"threads_used", stats.threads_num}};
}