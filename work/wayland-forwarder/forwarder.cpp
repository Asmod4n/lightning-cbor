// A test, not a part of the library: two processes carry the Wayland wire protocol of one client between them
// as CBOR. `near` is the compositor for the client; `far` is the client for the real compositor. Each Wayland
// message is one item: object, opcode and the bytes of its arguments. File descriptors travel beside the bytes.
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>

#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>
#include <string_view>
#include <system_error>
#include <vector>

namespace wire
{

#ifdef WITH_SCHEMA
// One message of the Wayland wire protocol, as an aggregate with its tag: what cbor::schema takes today.
struct message {
    static constexpr cbor::tag tag{70000};
    std::uint32_t object;
    std::uint16_t opcode;
    std::span<const std::byte> arguments;
};
namespace api = cbor::schema;
#else
// One message of the Wayland wire protocol. A class with a constructor, so it is no aggregate and needs its
// description.
class message
{
  public:
    std::uint32_t object = 0;
    std::uint16_t opcode = 0;
    std::span<const std::byte> arguments;
    message() = default;
    message(std::uint32_t object_of_the_message, std::uint16_t opcode_of_the_message, std::span<const std::byte> bytes)
        : object{object_of_the_message}, opcode{opcode_of_the_message}, arguments{bytes}
    {
    }
};

namespace api = cbor::structs;
#endif

// What one read from a Wayland socket gave: whole messages, in order.
struct batch {
    static constexpr cbor::tag tag{70001};
    std::vector<message> messages;
};

}
#ifndef WITH_SCHEMA
CBOR_DEFINE_TYPE_MEMBERS(wire::message, cbor::tag{70000}, object, opcode, arguments);
#endif

namespace
{

constexpr std::size_t size_of_a_header = 8;
constexpr std::size_t most_bytes_of_one_read = 4096;
constexpr std::size_t most_descriptors_of_one_read = 28;
constexpr std::size_t most_bytes_of_a_packet = 65536;
constexpr unsigned bits_of_the_opcode = 16;

[[noreturn]] void fail(const char *what)
{
    throw std::system_error(errno, std::generic_category(), what);
}

sockaddr_un address_of(std::string_view path)
{
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    std::ranges::copy(path.substr(0, sizeof(address.sun_path) - 1), address.sun_path);
    return address;
}

int connected_to(std::string_view path, int type)
{
    const int fd = socket(AF_UNIX, type | SOCK_CLOEXEC, 0);
    if (fd < 0)
        fail("socket");
    const sockaddr_un address = address_of(path);
    if (connect(fd, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) != 0)
        fail("connect");
    return fd;
}

int accepted_on(std::string_view path, int type)
{
    const int listener = socket(AF_UNIX, type | SOCK_CLOEXEC, 0);
    if (listener < 0)
        fail("socket");
    const sockaddr_un address = address_of(path);
    unlink(address.sun_path);
    if (bind(listener, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) != 0 || listen(listener, 1) != 0)
        fail("bind or listen");
    const int fd = accept4(listener, nullptr, nullptr, SOCK_CLOEXEC);
    if (fd < 0)
        fail("accept");
    close(listener);
    return fd;
}

struct received {
    std::size_t bytes = 0;
    std::vector<int> descriptors;
    bool closed = false;
};

received receive_with_descriptors(int fd, std::span<std::byte> into)
{
    alignas(cmsghdr) std::array<char, CMSG_SPACE(sizeof(int) * most_descriptors_of_one_read)> control{};
    iovec piece{into.data(), into.size()};
    msghdr header{};
    header.msg_iov = &piece;
    header.msg_iovlen = 1;
    header.msg_control = control.data();
    header.msg_controllen = control.size();
    const ssize_t count = recvmsg(fd, &header, MSG_CMSG_CLOEXEC);
    received result;
    if (count < 0)
        fail("recvmsg");
    if (count == 0) {
        result.closed = true;
        return result;
    }
    result.bytes = static_cast<std::size_t>(count);
    for (cmsghdr *part = CMSG_FIRSTHDR(&header); part != nullptr; part = CMSG_NXTHDR(&header, part)) {
        if (part->cmsg_level != SOL_SOCKET || part->cmsg_type != SCM_RIGHTS)
            continue;
        const std::size_t descriptors = (part->cmsg_len - CMSG_LEN(0)) / sizeof(int);
        const std::size_t before = result.descriptors.size();
        result.descriptors.resize(before + descriptors);
        std::memcpy(result.descriptors.data() + before, CMSG_DATA(part), descriptors * sizeof(int));
    }
    return result;
}

void send_with_descriptors(int fd, std::span<const std::byte> bytes, std::span<const int> descriptors)
{
    alignas(cmsghdr) std::array<char, CMSG_SPACE(sizeof(int) * most_descriptors_of_one_read)> control{};
    iovec piece{const_cast<std::byte *>(bytes.data()), bytes.size()};
    msghdr header{};
    header.msg_iov = &piece;
    header.msg_iovlen = 1;
    if (!descriptors.empty()) {
        header.msg_control = control.data();
        header.msg_controllen = CMSG_SPACE(sizeof(int) * descriptors.size());
        cmsghdr *part = CMSG_FIRSTHDR(&header);
        part->cmsg_level = SOL_SOCKET;
        part->cmsg_type = SCM_RIGHTS;
        part->cmsg_len = CMSG_LEN(sizeof(int) * descriptors.size());
        std::memcpy(CMSG_DATA(part), descriptors.data(), descriptors.size() * sizeof(int));
    }
    std::size_t sent = 0;
    while (sent < bytes.size()) {
        piece.iov_base = const_cast<std::byte *>(bytes.data()) + sent;
        piece.iov_len = bytes.size() - sent;
        const ssize_t count = sendmsg(fd, &header, MSG_NOSIGNAL);
        if (count < 0)
            fail("sendmsg");
        sent += static_cast<std::size_t>(count);
        header.msg_control = nullptr;
        header.msg_controllen = 0;
    }
    for (const int descriptor : descriptors)
        close(descriptor);
}

struct counts {
    std::uint64_t messages = 0;
    std::uint64_t packets = 0;
    std::uint64_t bytes_of_wayland = 0;
    std::uint64_t bytes_of_cbor = 0;
};

// Wayland to CBOR: the whole messages that `pending` holds become one batch on the link.
bool carry_to_the_link(int wayland, int link, std::vector<std::byte> &pending, std::vector<std::byte> &packet, counts &seen)
{
    const std::size_t before = pending.size();
    pending.resize(before + most_bytes_of_one_read);
    received got = receive_with_descriptors(wayland, std::span{pending}.subspan(before));
    pending.resize(before + got.bytes);
    if (got.closed)
        return false;
    wire::batch whole;
    std::size_t at = 0;
    while (pending.size() - at >= size_of_a_header) {
        std::uint32_t object = 0, size_and_opcode = 0;
        std::memcpy(&object, pending.data() + at, sizeof(object));
        std::memcpy(&size_and_opcode, pending.data() + at + sizeof(object), sizeof(size_and_opcode));
        const std::size_t size = size_and_opcode >> bits_of_the_opcode;
        if (size < size_of_a_header)
            throw std::runtime_error("a Wayland message is shorter than its header");
        if (pending.size() - at < size)
            break;
        whole.messages.push_back(wire::message{object, static_cast<std::uint16_t>(size_and_opcode),
                                               std::span<const std::byte>{pending}.subspan(at + size_of_a_header, size - size_of_a_header)});
        at += size;
    }
    if (!whole.messages.empty() || !got.descriptors.empty()) {
        packet.clear();
        wire::api::encode(packet, whole);
        send_with_descriptors(link, packet, got.descriptors);
        seen.messages += whole.messages.size();
        seen.packets += 1;
        seen.bytes_of_wayland += at;
        seen.bytes_of_cbor += packet.size();
    }
    pending.erase(pending.begin(), pending.begin() + static_cast<std::ptrdiff_t>(at));
    return true;
}

// CBOR to Wayland: one packet of the link is one batch, and its messages go out in the wire format.
bool carry_to_wayland(int link, int wayland, std::vector<std::byte> &packet, std::vector<std::byte> &out)
{
    packet.resize(most_bytes_of_a_packet);
    received got = receive_with_descriptors(link, packet);
    if (got.closed)
        return false;
    packet.resize(got.bytes);
    wire::batch whole;
    const cbor::decode_result result = wire::api::decode(packet, whole);
    if (result.ec != cbor::errc{})
        throw std::runtime_error("a packet of the link is no batch");
    out.clear();
    for (const wire::message &one : whole.messages) {
        const std::uint32_t size_and_opcode =
            static_cast<std::uint32_t>((one.arguments.size() + size_of_a_header) << bits_of_the_opcode) | one.opcode;
        const std::size_t before = out.size();
        out.resize(before + size_of_a_header);
        std::memcpy(out.data() + before, &one.object, sizeof(one.object));
        std::memcpy(out.data() + before + sizeof(one.object), &size_and_opcode, sizeof(size_and_opcode));
        out.insert(out.end(), one.arguments.begin(), one.arguments.end());
    }
    send_with_descriptors(wayland, out, got.descriptors);
    return true;
}

}

int main(int argc, char **argv)
{
    if (argc != 4) {
        std::fputs("usage: forwarder near <socket of the client> <socket of the link>\n"
                   "       forwarder far <socket of the link> <socket of the compositor>\n", stderr);
        return 2;
    }
    try {
        const std::string_view role = argv[1];
        int wayland = -1, link = -1;
        if (role == "far") {
            link = accepted_on(argv[2], SOCK_SEQPACKET);
            wayland = connected_to(argv[3], SOCK_STREAM);
        } else {
            wayland = accepted_on(argv[2], SOCK_STREAM);
            link = connected_to(argv[3], SOCK_SEQPACKET);
        }
        std::vector<std::byte> pending, packet, out;
        counts seen;
        std::array<pollfd, 2> watched{pollfd{wayland, POLLIN, 0}, pollfd{link, POLLIN, 0}};
        bool open = true;
        while (open) {
            if (poll(watched.data(), watched.size(), -1) < 0)
                fail("poll");
            if ((watched[0].revents & (POLLIN | POLLHUP)) != 0)
                open = carry_to_the_link(wayland, link, pending, packet, seen);
            if (open && (watched[1].revents & (POLLIN | POLLHUP)) != 0)
                open = carry_to_wayland(link, wayland, packet, out);
        }
        std::fprintf(stderr, "%s: %llu messages in %llu packets to the link, %llu bytes of Wayland as %llu bytes of CBOR\n",
                     argv[1], static_cast<unsigned long long>(seen.messages), static_cast<unsigned long long>(seen.packets),
                     static_cast<unsigned long long>(seen.bytes_of_wayland), static_cast<unsigned long long>(seen.bytes_of_cbor));
    } catch (const std::exception &error) {
        std::fprintf(stderr, "%s: %s\n", argv[1], error.what());
        return 1;
    }
    return 0;
}
