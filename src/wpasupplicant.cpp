#include "wpasupplicant.hpp"
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <cstring>
#include <format>
#include <algorithm>

namespace wpasupplicant {

// Error category implementation
const char* WpaErrorCategory::name() const noexcept {
    return "wpasupplicant";
}

std::string WpaErrorCategory::message(int ev) const {
    switch (static_cast<WpaError>(ev)) {
        case WpaError::Success:
            return "Success";
        case WpaError::InvalidConnection:
            return "Invalid connection";
        case WpaError::SendFailed:
            return "Failed to send request";
        case WpaError::ReceiveFailed:
            return "Failed to receive reply";
        case WpaError::UnexpectedReply:
            return "Unexpected reply from wpa_supplicant";
        case WpaError::SocketError:
            return "Socket operation failed";
        case WpaError::InvalidParameter:
            return "Invalid parameter";
        default:
            return "Unknown error";
    }
}

const std::error_category& wpa_category() {
    static WpaErrorCategory instance;
    return instance;
}

std::error_code make_error_code(WpaError e) {
    return {static_cast<int>(e), wpa_category()};
}

// Implementation class
class Connection::Impl {
public:
    int sockfd = -1;
    std::string local_socket;
    std::string remote_socket;

    ~Impl() {
        if (sockfd >= 0) {
            close(sockfd);
            sockfd = -1;
        }
        if (!local_socket.empty()) {
            unlink(local_socket.c_str());
        }
    }
};

// Static factory method
std::expected<Connection, std::error_code> Connection::connect(const std::string& remote_socket) {
    Connection conn;
    conn.impl_ = std::make_unique<Impl>();

    // Create a temporary socket name
    char temp_path[] = "/tmp/wpa_supplicant_XXXXXX";
    int temp_fd = mkstemp(temp_path);
    if (temp_fd < 0) {
        return std::unexpected(std::error_code(errno, std::system_category()));
    }
    close(temp_fd);
    unlink(temp_path);

    conn.impl_->local_socket = temp_path;
    conn.impl_->remote_socket = remote_socket;

    // Create Unix datagram socket
    conn.impl_->sockfd = socket(AF_UNIX, SOCK_DGRAM, 0);
    if (conn.impl_->sockfd < 0) {
        return std::unexpected(std::error_code(errno, std::system_category()));
    }

    // Bind to local address
    struct sockaddr_un local_addr{};
    local_addr.sun_family = AF_UNIX;
    strncpy(local_addr.sun_path, conn.impl_->local_socket.c_str(), sizeof(local_addr.sun_path) - 1);

    if (bind(conn.impl_->sockfd, reinterpret_cast<struct sockaddr*>(&local_addr), sizeof(local_addr)) < 0) {
        return std::unexpected(std::error_code(errno, std::system_category()));
    }

    // Connect to remote address
    struct sockaddr_un remote_addr{};
    remote_addr.sun_family = AF_UNIX;
    strncpy(remote_addr.sun_path, remote_socket.c_str(), sizeof(remote_addr.sun_path) - 1);

    if (::connect(conn.impl_->sockfd, reinterpret_cast<struct sockaddr*>(&remote_addr), sizeof(remote_addr)) < 0) {
        return std::unexpected(std::error_code(errno, std::system_category()));
    }

    return conn;
}

Connection::~Connection() = default;

Connection::Connection(Connection&& other) noexcept = default;
Connection& Connection::operator=(Connection&& other) noexcept = default;

bool Connection::is_valid() const {
    return impl_ && impl_->sockfd >= 0;
}

std::expected<std::string, std::error_code> Connection::send_request(const std::string& message) {
    if (!is_valid()) {
        return std::unexpected(make_error_code(WpaError::InvalidConnection));
    }

    ssize_t sent = send(impl_->sockfd, message.data(), message.size(), 0);
    if (sent < 0 || static_cast<size_t>(sent) != message.size()) {
        return std::unexpected(make_error_code(WpaError::SendFailed));
    }

    char buffer[4096];
    ssize_t received = recv(impl_->sockfd, buffer, sizeof(buffer) - 1, 0);
    if (received < 0) {
        return std::unexpected(make_error_code(WpaError::ReceiveFailed));
    }

    buffer[received] = '\0';
    return std::string(buffer, received);
}

std::error_code Connection::send_request_ok(const std::string& message) {
    auto result = send_request(message);
    if (!result) {
        return result.error();
    }

    if (*result != "OK\n") {
        return make_error_code(WpaError::UnexpectedReply);
    }

    return {};
}

std::error_code Connection::set_network(int id, const std::string& field, const std::string& value) {
    return send_request_ok(std::format("SET_NETWORK {} {} {}", id, field, value));
}

std::error_code Connection::set_network_quoted(int id, const std::string& field, const std::string& value) {
    return set_network(id, field, std::format("\"{}\"", value));
}

std::error_code Connection::set_network_wep_keys(int id, KeyFormat format, const std::vector<std::string>& keys) {
    for (size_t i = 0; i < keys.size(); ++i) {
        std::error_code ec;
        switch (format) {
            case KeyFormat::ASCII:
                ec = set_network_quoted(id, std::format("wep_key{}", i), keys[i]);
                break;
            case KeyFormat::HEX:
                ec = set_network(id, std::format("wep_key{}", i), keys[i]);
                break;
        }
        if (ec) {
            return ec;
        }
    }
    return {};
}

std::expected<std::string, std::error_code> Connection::get_network(int id, const std::string& field) {
    return send_request(std::format("GET_NETWORK {} {}", id, field));
}

std::expected<int, std::error_code> Connection::add_network() {
    auto result = send_request("ADD_NETWORK");
    if (!result) {
        return std::unexpected(result.error());
    }

    try {
        // Remove trailing whitespace
        std::string value = *result;
        value.erase(std::find_if(value.rbegin(), value.rend(),
            [](unsigned char ch) { return !std::isspace(ch); }).base(), value.end());
        return std::stoi(value);
    } catch (...) {
        return std::unexpected(make_error_code(WpaError::UnexpectedReply));
    }
}

std::error_code Connection::remove_network(int id) {
    return send_request_ok(std::format("REMOVE_NETWORK {}", id));
}

std::error_code Connection::remove_all_networks() {
    return send_request_ok("REMOVE_NETWORK all");
}

std::error_code Connection::set_global_parameter(const std::string& field, const std::string& value) {
    return send_request_ok(std::format("SET {} {}", field, value));
}

std::error_code Connection::select_network(int id) {
    return send_request_ok(std::format("SELECT_NETWORK {}", id));
}

std::error_code Connection::enable_network(int id) {
    return send_request_ok(std::format("ENABLE_NETWORK {}", id));
}

std::error_code Connection::enable_all_networks() {
    return send_request_ok("ENABLE_NETWORK all");
}

std::error_code Connection::disable_network(int id) {
    return send_request_ok(std::format("DISABLE_NETWORK {}", id));
}

std::error_code Connection::disable_all_networks() {
    return send_request_ok("DISABLE_NETWORK all");
}

std::error_code Connection::reassociate() {
    return send_request_ok("REASSOCIATE");
}

std::error_code Connection::reconnect() {
    return send_request_ok("RECONNECT");
}

std::expected<std::string, std::error_code> Connection::list_networks() {
    return send_request("LIST_NETWORKS");
}

std::expected<int, std::error_code> Connection::num_of_networks() {
    auto result = list_networks();
    if (!result) {
        return std::unexpected(result.error());
    }

    // Count newlines, subtract 1 for the header
    int count = std::count(result->begin(), result->end(), '\n') - 1;
    return std::max(0, count);
}

std::error_code Connection::reconfigure() {
    return send_request_ok("RECONFIGURE");
}

std::expected<std::string, std::error_code> Connection::status() {
    return send_request("STATUS");
}

std::expected<std::string, std::error_code> Connection::status_verbose() {
    return send_request("STATUS-VERBOSE");
}

std::error_code Connection::ping() {
    auto result = send_request("PING");
    if (!result) {
        return result.error();
    }

    if (*result != "PONG\n") {
        return make_error_code(WpaError::UnexpectedReply);
    }

    return {};
}

std::error_code Connection::save_config() {
    return send_request_ok("SAVE_CONFIG");
}

std::expected<std::string, std::error_code> Connection::interfaces() {
    return send_request("INTERFACES");
}

std::expected<std::string, std::error_code> Connection::ifname() {
    return send_request("IFNAME");
}

std::expected<std::string, std::error_code> Connection::bss(int id) {
    return send_request(std::format("BSS {}", id));
}

} // namespace wpasupplicant
