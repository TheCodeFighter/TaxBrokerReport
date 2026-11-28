#pragma once

#include <boost/asio/ip/tcp.hpp>

namespace taxbroker {

/// Keeps the listening socket out of the child processes the server starts (the browser program):
/// close-on-exec on POSIX, no handle inheritance on Windows. Throws `std::runtime_error` when
/// Windows refuses the change.
void keepFromChildProcesses(boost::asio::ip::tcp::acceptor& aAcceptor);

} // namespace taxbroker
