#include "wpasupplicant.hpp"
#include <iostream>
#include <format>

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <wpa_supplicant_socket_path>\n";
        std::cerr << "Example: " << argv[0] << " /var/run/wpa_supplicant\n";
        return 1;
    }

    // Connect to wpa_supplicant
    auto conn = wpasupplicant::Connection::connect(argv[1]);
    if (!conn) {
        std::cerr << "Failed to connect: " << conn.error().message() << "\n";
        return 1;
    }

    std::cout << "Connected to wpa_supplicant\n";

    // Test the connection with ping
    if (auto err = conn->ping()) {
        std::cerr << "Ping failed: " << err.message() << "\n";
        return 1;
    }
    std::cout << "Ping successful\n";

    // Get current status
    auto status = conn->status();
    if (status) {
        std::cout << "\nCurrent status:\n" << *status << "\n";
    } else {
        std::cerr << "Failed to get status: " << status.error().message() << "\n";
    }

    // Get interface name
    auto ifname = conn->ifname();
    if (ifname) {
        std::cout << "\nInterface name: " << *ifname << "\n";
    }

    // List configured networks
    auto networks = conn->list_networks();
    if (networks) {
        std::cout << "\nConfigured networks:\n" << *networks << "\n";
    }

    // Get number of networks
    auto num = conn->num_of_networks();
    if (num) {
        std::cout << "Total networks: " << *num << "\n";
    }

    // Example: Add a new network
    auto network_id = conn->add_network();
    if (network_id) {
        std::cout << "\nAdded new network with ID: " << *network_id << "\n";

        // Configure the network
        if (auto err = conn->set_network_quoted(*network_id, "ssid", "example_network")) {
            std::cerr << "Failed to set SSID: " << err.message() << "\n";
        } else {
            std::cout << "Set SSID to 'example_network'\n";
        }

        // Note: In a real application, you would set the password here
        // conn->set_network_quoted(*network_id, "psk", "your_password");

        // Remove the test network
        if (auto err = conn->remove_network(*network_id)) {
            std::cerr << "Failed to remove network: " << err.message() << "\n";
        } else {
            std::cout << "Removed test network\n";
        }
    }

    std::cout << "\nExample completed successfully\n";
    return 0;
}
