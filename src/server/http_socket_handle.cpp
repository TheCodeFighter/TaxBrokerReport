#include "http_socket_handle.hpp"

#include <stdexcept>

#if defined(_WIN32)
#include <windows.h>
#else
#include <fcntl.h>
#endif

namespace taxbroker {

void keepFromChildProcesses(boost::asio::ip::tcp::acceptor& aAcceptor) {
#if defined(_WIN32)
    // Winsock sockets are inheritable by default; a browser program started with inherited handles
    // would keep the port open after the server ends.
    // On Windows Asio's native handle is a small wrapper class, not a plain SOCKET: convert it
    // to the SOCKET first, then to a HANDLE (a reinterpret_cast cannot use the conversion).
    const SOCKET rawSocket = aAcceptor.native_handle();
    const HANDLE socket = reinterpret_cast<HANDLE>(rawSocket);

    if (!::SetHandleInformation(socket, HANDLE_FLAG_INHERIT, 0))
    {
        throw std::runtime_error("cannot listen: the socket could not be kept from other programs");
    }
#else
    // Asio does not mark its sockets close-on-exec, so the browser program would keep the port
    // open after the server ends. It cannot fail on an open socket.
    (void)::fcntl(aAcceptor.native_handle(), F_SETFD, FD_CLOEXEC);
#endif
}

} // namespace taxbroker
