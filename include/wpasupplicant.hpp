#ifndef WPASUPPLICANT_HPP
#define WPASUPPLICANT_HPP

#include <string>
#include <vector>
#include <memory>
#include <system_error>
#include <expected>

namespace wpasupplicant {

/**
 * Represents the format of WEP keys
 */
enum class KeyFormat {
    ASCII,
    HEX
};

/**
 * Connection to wpa_supplicant via Unix domain socket
 *
 * This class provides a control interface to a wpa_supplicant process.
 * The connection is made through a Unix domain socket (unixgram).
 *
 * Example usage:
 *   auto conn = Connection::connect("/var/run/wpa_supplicant");
 *   if (conn) {
 *       conn->set_network_quoted(id, "ssid", "my_network");
 *       conn->set_network_quoted(id, "psk", "my_password");
 *   }
 */
class Connection {
public:
    /**
     * Connect to wpa_supplicant at the given socket path
     *
     * @param remote_socket Path to the wpa_supplicant control socket
     * @return Connection object or error
     */
    static std::expected<Connection, std::error_code> connect(const std::string& remote_socket);

    /**
     * Destructor - closes the connection and cleans up
     */
    ~Connection();

    // Disable copy, enable move
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;
    Connection(Connection&& other) noexcept;
    Connection& operator=(Connection&& other) noexcept;

    /**
     * Set a network parameter
     *
     * @param id Network ID
     * @param field Parameter name
     * @param value Parameter value (unquoted)
     * @return Error code if failed
     */
    std::error_code set_network(int id, const std::string& field, const std::string& value);

    /**
     * Set a network parameter with quoted value
     *
     * @param id Network ID
     * @param field Parameter name
     * @param value Parameter value (will be quoted)
     * @return Error code if failed
     */
    std::error_code set_network_quoted(int id, const std::string& field, const std::string& value);

    /**
     * Set WEP keys for a network
     *
     * @param id Network ID
     * @param format Key format (ASCII or HEX)
     * @param keys Vector of WEP keys
     * @return Error code if failed
     */
    std::error_code set_network_wep_keys(int id, KeyFormat format, const std::vector<std::string>& keys);

    /**
     * Get a network parameter value
     *
     * @param id Network ID
     * @param field Parameter name
     * @return Parameter value or error
     */
    std::expected<std::string, std::error_code> get_network(int id, const std::string& field);

    /**
     * Add a new empty network
     *
     * @return Network ID or error
     */
    std::expected<int, std::error_code> add_network();

    /**
     * Remove a network
     *
     * @param id Network ID to remove
     * @return Error code if failed
     */
    std::error_code remove_network(int id);

    /**
     * Remove all networks
     *
     * @return Error code if failed
     */
    std::error_code remove_all_networks();

    /**
     * Set a global wpa_supplicant parameter
     *
     * @param field Parameter name
     * @param value Parameter value
     * @return Error code if failed
     */
    std::error_code set_global_parameter(const std::string& field, const std::string& value);

    /**
     * Select a network (and disable others)
     *
     * @param id Network ID
     * @return Error code if failed
     */
    std::error_code select_network(int id);

    /**
     * Enable a network
     *
     * @param id Network ID
     * @return Error code if failed
     */
    std::error_code enable_network(int id);

    /**
     * Enable all networks
     *
     * @return Error code if failed
     */
    std::error_code enable_all_networks();

    /**
     * Disable a network
     *
     * @param id Network ID
     * @return Error code if failed
     */
    std::error_code disable_network(int id);

    /**
     * Disable all networks
     *
     * @return Error code if failed
     */
    std::error_code disable_all_networks();

    /**
     * Force reassociation with current network
     *
     * @return Error code if failed
     */
    std::error_code reassociate();

    /**
     * Attempt to reconnect if disconnected
     *
     * @return Error code if failed
     */
    std::error_code reconnect();

    /**
     * List configured networks
     *
     * @return Network list string or error
     */
    std::expected<std::string, std::error_code> list_networks();

    /**
     * Get the number of configured networks
     *
     * @return Network count or error
     */
    std::expected<int, std::error_code> num_of_networks();

    /**
     * Force wpa_supplicant to re-read its configuration
     * This wipes out any runtime-configured networks
     *
     * @return Error code if failed
     */
    std::error_code reconfigure();

    /**
     * Get current connection status
     *
     * @return Status string or error
     */
    std::expected<std::string, std::error_code> status();

    /**
     * Get verbose connection status
     *
     * @return Verbose status string or error
     */
    std::expected<std::string, std::error_code> status_verbose();

    /**
     * Test if wpa_supplicant is responding
     *
     * @return Error code if connection is down
     */
    std::error_code ping();

    /**
     * Save current configuration to file
     *
     * @return Error code if failed
     */
    std::error_code save_config();

    /**
     * List available interfaces
     *
     * @return Interface list or error
     */
    std::expected<std::string, std::error_code> interfaces();

    /**
     * Get current interface name
     *
     * @return Interface name or error
     */
    std::expected<std::string, std::error_code> ifname();

    /**
     * Get detailed BSS (Basic Service Set) scan results
     *
     * @param id BSS ID
     * @return BSS information or error
     */
    std::expected<std::string, std::error_code> bss(int id);

private:
    Connection() = default;

    /**
     * Send a request and return the reply
     */
    std::expected<std::string, std::error_code> send_request(const std::string& message);

    /**
     * Send a request and verify the reply is "OK"
     */
    std::error_code send_request_ok(const std::string& message);

    /**
     * Check if connection is valid
     */
    bool is_valid() const;

    class Impl;
    std::unique_ptr<Impl> impl_;
};

/**
 * Error codes for wpa_supplicant operations
 */
enum class WpaError {
    Success = 0,
    InvalidConnection,
    SendFailed,
    ReceiveFailed,
    UnexpectedReply,
    SocketError,
    InvalidParameter
};

/**
 * Error category for wpa_supplicant errors
 */
class WpaErrorCategory : public std::error_category {
public:
    const char* name() const noexcept override;
    std::string message(int ev) const override;
};

const std::error_category& wpa_category();

std::error_code make_error_code(WpaError e);

} // namespace wpasupplicant

namespace std {
    template <>
    struct is_error_code_enum<wpasupplicant::WpaError> : true_type {};
}

#endif // WPASUPPLICANT_HPP
