#include "server/http_socket_handle.hpp"

#include <boost/asio.hpp>

#include <gtest/gtest.h>

#if defined(_WIN32)
#include <windows.h>
#else
#include <fcntl.h>
#endif

namespace {
using namespace taxbroker;

TEST(HttpSocketHandleTest, ListeningSocketIsNotPassedToChildProcesses) {
    boost::asio::io_context context;
    boost::asio::ip::tcp::acceptor acceptor(context);
    const boost::asio::ip::tcp::endpoint endpoint(boost::asio::ip::make_address("127.0.0.1"), 0);

    acceptor.open(endpoint.protocol());
    acceptor.bind(endpoint);
    acceptor.listen();

    keepFromChildProcesses(acceptor);

#if defined(_WIN32)
    // Asio's native handle on Windows is a wrapper class: convert it to the SOCKET first.
    const SOCKET rawSocket = acceptor.native_handle();
    DWORD flags = 0;

    ASSERT_TRUE(::GetHandleInformation(reinterpret_cast<HANDLE>(rawSocket), &flags));

    // HANDLE_FLAG_INHERIT is the only inheritance flag; 0 means no child gets the socket.
    EXPECT_EQ(flags & HANDLE_FLAG_INHERIT, 0UL);
#else
    const int flags = ::fcntl(acceptor.native_handle(), F_GETFD);

    // FD_CLOEXEC is set, so an exec'd program (the browser) does not get the socket.
    EXPECT_EQ(flags & FD_CLOEXEC, FD_CLOEXEC);
#endif
}

} // namespace
