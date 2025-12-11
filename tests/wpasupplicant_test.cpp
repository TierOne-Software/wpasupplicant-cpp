#include <gtest/gtest.h>
#include <gmock/gmock.h>
#include "wpasupplicant.hpp"
#include <thread>
#include <chrono>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <cstring>

using namespace wpasupplicant;
using namespace std::chrono_literals;

// Test fixture with mock wpa_supplicant server
class WpaSupplicantTest : public ::testing::Test {
protected:
    static constexpr const char* IMPOSTER_PATH = "/tmp/wpa_supplicant_imposter_test";
    int server_fd = -1;
    std::thread server_thread;
    std::atomic<bool> server_running{false};
    std::string custom_reply;

    void SetUp() override {
        // Remove any existing socket
        unlink(IMPOSTER_PATH);

        // Create server socket
        server_fd = socket(AF_UNIX, SOCK_DGRAM, 0);
        ASSERT_GE(server_fd, 0) << "Failed to create server socket: " << strerror(errno);

        struct sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        strncpy(addr.sun_path, IMPOSTER_PATH, sizeof(addr.sun_path) - 1);

        int result = bind(server_fd, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr));
        ASSERT_GE(result, 0) << "Failed to bind server socket: " << strerror(errno);

        // Start server thread
        server_running = true;
        server_thread = std::thread(&WpaSupplicantTest::run_server, this);

        // Give server time to start
        std::this_thread::sleep_for(100ms);
    }

    void TearDown() override {
        server_running = false;
        if (server_thread.joinable()) {
            server_thread.join();
        }
        if (server_fd >= 0) {
            close(server_fd);
        }
        unlink(IMPOSTER_PATH);
        custom_reply.clear();
    }

    void run_server() {
        char buffer[4096];
        struct sockaddr_un client_addr{};
        socklen_t client_len = sizeof(client_addr);

        while (server_running) {
            // Set read timeout
            struct timeval tv{};
            tv.tv_sec = 0;
            tv.tv_usec = 100000; // 100ms
            setsockopt(server_fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

            ssize_t n = recvfrom(server_fd, buffer, sizeof(buffer) - 1, 0,
                                 reinterpret_cast<struct sockaddr*>(&client_addr), &client_len);

            if (n > 0) {
                buffer[n] = '\0';
                std::string request(buffer);

                // Determine response
                std::string response;
                if (!custom_reply.empty()) {
                    response = custom_reply;
                    custom_reply.clear();
                } else if (request == "PING") {
                    response = "PONG\n";
                } else if (request == "ADD_NETWORK") {
                    response = "1\n";
                } else if (request.starts_with("GET_NETWORK")) {
                    response = "test_value";
                } else if (request == "LIST_NETWORKS") {
                    response = "network id / ssid / bssid / flags\n";
                } else if (request == "STATUS") {
                    response = "wpa_state=COMPLETED\n";
                } else if (request == "STATUS-VERBOSE") {
                    response = "wpa_state=COMPLETED\nverbose=yes\n";
                } else if (request == "INTERFACES") {
                    response = "wlan0\n";
                } else if (request == "IFNAME") {
                    response = "wlan0\n";
                } else if (request.starts_with("BSS")) {
                    response = "bssid=00:11:22:33:44:55\n";
                } else {
                    response = "OK\n";
                }

                sendto(server_fd, response.c_str(), response.size(), 0,
                       reinterpret_cast<struct sockaddr*>(&client_addr), client_len);
            }
        }
    }

    void set_next_reply(const std::string& reply) {
        custom_reply = reply;
    }
};

// Basic connection tests
TEST_F(WpaSupplicantTest, ConnectSuccess) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value()) << "Failed to connect";
}

TEST_F(WpaSupplicantTest, ConnectInvalidPath) {
    auto conn = Connection::connect("/nonexistent/path/to/socket");
    ASSERT_FALSE(conn.has_value()) << "Should fail to connect to nonexistent socket";
}

TEST_F(WpaSupplicantTest, PingTest) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto err = conn->ping();
    EXPECT_FALSE(err) << "Ping should succeed: " << err.message();
}

// Network management tests
TEST_F(WpaSupplicantTest, SetNetwork) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto err = conn->set_network(0, "ssid", "test_network");
    EXPECT_FALSE(err) << "SetNetwork should succeed: " << err.message();
}

TEST_F(WpaSupplicantTest, SetNetworkQuoted) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto err = conn->set_network_quoted(0, "ssid", "my network");
    EXPECT_FALSE(err) << "SetNetworkQuoted should succeed: " << err.message();
}

TEST_F(WpaSupplicantTest, SetNetworkWepKeysASCII) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    std::vector<std::string> keys = {"key1", "key2", "key3", "key4"};
    auto err = conn->set_network_wep_keys(0, KeyFormat::ASCII, keys);
    EXPECT_FALSE(err) << "SetNetworkWepKeys ASCII should succeed: " << err.message();
}

TEST_F(WpaSupplicantTest, SetNetworkWepKeysHex) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    std::vector<std::string> keys = {"ABCD", "1234"};
    auto err = conn->set_network_wep_keys(0, KeyFormat::HEX, keys);
    EXPECT_FALSE(err) << "SetNetworkWepKeys HEX should succeed: " << err.message();
}

TEST_F(WpaSupplicantTest, GetNetwork) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto result = conn->get_network(0, "ssid");
    ASSERT_TRUE(result.has_value()) << "GetNetwork should succeed";
    EXPECT_EQ(*result, "test_value");
}

TEST_F(WpaSupplicantTest, AddNetwork) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto result = conn->add_network();
    ASSERT_TRUE(result.has_value()) << "AddNetwork should succeed";
    EXPECT_EQ(*result, 1);
}

TEST_F(WpaSupplicantTest, RemoveNetwork) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto err = conn->remove_network(1);
    EXPECT_FALSE(err) << "RemoveNetwork should succeed: " << err.message();
}

TEST_F(WpaSupplicantTest, RemoveAllNetworks) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto err = conn->remove_all_networks();
    EXPECT_FALSE(err) << "RemoveAllNetworks should succeed: " << err.message();
}

TEST_F(WpaSupplicantTest, SetGlobalParameter) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto err = conn->set_global_parameter("country", "US");
    EXPECT_FALSE(err) << "SetGlobalParameter should succeed: " << err.message();
}

// Network control tests
TEST_F(WpaSupplicantTest, SelectNetwork) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto err = conn->select_network(1);
    EXPECT_FALSE(err) << "SelectNetwork should succeed: " << err.message();
}

TEST_F(WpaSupplicantTest, EnableNetwork) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto err = conn->enable_network(1);
    EXPECT_FALSE(err) << "EnableNetwork should succeed: " << err.message();
}

TEST_F(WpaSupplicantTest, EnableAllNetworks) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto err = conn->enable_all_networks();
    EXPECT_FALSE(err) << "EnableAllNetworks should succeed: " << err.message();
}

TEST_F(WpaSupplicantTest, DisableNetwork) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto err = conn->disable_network(1);
    EXPECT_FALSE(err) << "DisableNetwork should succeed: " << err.message();
}

TEST_F(WpaSupplicantTest, DisableAllNetworks) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto err = conn->disable_all_networks();
    EXPECT_FALSE(err) << "DisableAllNetworks should succeed: " << err.message();
}

TEST_F(WpaSupplicantTest, Reassociate) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto err = conn->reassociate();
    EXPECT_FALSE(err) << "Reassociate should succeed: " << err.message();
}

TEST_F(WpaSupplicantTest, Reconnect) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto err = conn->reconnect();
    EXPECT_FALSE(err) << "Reconnect should succeed: " << err.message();
}

// Information query tests
TEST_F(WpaSupplicantTest, ListNetworks) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto result = conn->list_networks();
    ASSERT_TRUE(result.has_value()) << "ListNetworks should succeed";
    EXPECT_THAT(*result, ::testing::HasSubstr("network id"));
}

TEST_F(WpaSupplicantTest, NumOfNetworks) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto result = conn->num_of_networks();
    ASSERT_TRUE(result.has_value()) << "NumOfNetworks should succeed";
    EXPECT_GE(*result, 0);
}

TEST_F(WpaSupplicantTest, Reconfigure) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto err = conn->reconfigure();
    EXPECT_FALSE(err) << "Reconfigure should succeed: " << err.message();
}

TEST_F(WpaSupplicantTest, Status) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto result = conn->status();
    ASSERT_TRUE(result.has_value()) << "Status should succeed";
    EXPECT_THAT(*result, ::testing::HasSubstr("wpa_state"));
}

TEST_F(WpaSupplicantTest, StatusVerbose) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto result = conn->status_verbose();
    ASSERT_TRUE(result.has_value()) << "StatusVerbose should succeed";
    EXPECT_THAT(*result, ::testing::HasSubstr("wpa_state"));
}

TEST_F(WpaSupplicantTest, SaveConfig) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto err = conn->save_config();
    EXPECT_FALSE(err) << "SaveConfig should succeed: " << err.message();
}

TEST_F(WpaSupplicantTest, Interfaces) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto result = conn->interfaces();
    ASSERT_TRUE(result.has_value()) << "Interfaces should succeed";
    EXPECT_FALSE(result->empty());
}

TEST_F(WpaSupplicantTest, Ifname) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto result = conn->ifname();
    ASSERT_TRUE(result.has_value()) << "Ifname should succeed";
    EXPECT_FALSE(result->empty());
}

TEST_F(WpaSupplicantTest, BSS) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    auto result = conn->bss(0);
    ASSERT_TRUE(result.has_value()) << "BSS should succeed";
    EXPECT_THAT(*result, ::testing::HasSubstr("bssid"));
}

// Error handling tests
TEST_F(WpaSupplicantTest, UnexpectedReply) {
    auto conn = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn.has_value());

    set_next_reply("FAIL\n");
    auto err = conn->set_network(0, "ssid", "test");
    EXPECT_TRUE(err) << "Should fail with unexpected reply";
    EXPECT_EQ(err, make_error_code(WpaError::UnexpectedReply));
}

TEST_F(WpaSupplicantTest, MoveSemantics) {
    auto conn1 = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn1.has_value());

    // Move construction
    auto conn2 = std::move(*conn1);
    auto err = conn2.ping();
    EXPECT_FALSE(err) << "Moved connection should work";

    // Move assignment
    auto conn3 = Connection::connect(IMPOSTER_PATH);
    ASSERT_TRUE(conn3.has_value());
    conn2 = std::move(*conn3);
    err = conn2.ping();
    EXPECT_FALSE(err) << "Move-assigned connection should work";
}

int main(int argc, char **argv) {
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
