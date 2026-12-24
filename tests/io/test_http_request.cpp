// The HTTP the live web preview reads (io/HttpRequest.hpp): request heads, the ranges Safari asks
// videos for, and which sites may read what's served.

#include "io/HttpRequest.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace gv::io;

TEST_CASE("A request's method, path and headers are read")
{
    const auto request = ParseHttpRequest("GET /live/a%20b.png?x HTTP/1.1\r\n"
                                          "Host: 127.0.0.1:7480\r\nRANGE:  bytes=0-1 \r\n\r\n");
    REQUIRE(request.has_value());
    CHECK(request->method == "GET");
    CHECK(request->path == "/live/a%20b.png?x");
    CHECK(request->Header("host") == "127.0.0.1:7480");
    CHECK(request->Header("range") == "bytes=0-1");
    CHECK(request->Header("origin").empty());

    CHECK_FALSE(ParseHttpRequest("").has_value());
    CHECK_FALSE(ParseHttpRequest("hello there\r\n\r\n").has_value());
}

TEST_CASE("A range picks part of a file")
{
    const auto isPart = [](const char* range, uint64_t first, uint64_t length) {
        const auto part = ParseRange(range, 100);
        return part && !part->isWhole && part->first == first && part->length == length;
    };
    CHECK(isPart("bytes=0-1", 0, 2)); // Safari's first question about a video.
    CHECK(isPart("bytes=40-", 40, 60));
    CHECK(isPart("bytes=40-1000", 40, 60));
    CHECK(isPart("bytes=-30", 70, 30));
    CHECK(isPart("bytes=-1000", 0, 100));

    for (const char* unread : {"", "bytes=0-1,5-6", "bytes=9-3", "lines=1-2", "bytes=-"})
    {
        INFO(unread);
        const auto part = ParseRange(unread, 100);
        REQUIRE(part.has_value());
        CHECK(part->isWhole);
        CHECK(part->length == 100);
    }

    CHECK_FALSE(ParseRange("bytes=100-", 100).has_value());
    CHECK_FALSE(ParseRange("bytes=-0", 100).has_value());
}

TEST_CASE("Only sites served from this Mac count as its own")
{
    for (const char* own : {"http://localhost:3000", "https://127.0.0.1", "http://[::1]:8080",
                            "http://my-site.localhost:5173"})
    {
        INFO(own);
        CHECK(IsSiteOnThisMac(own));
    }
    for (const char* other : {"", "null", "https://example.com", "http://localhost.example.com",
                              "http://127.0.0.1.example.com:80", "ftp://localhost"})
    {
        INFO(other);
        CHECK_FALSE(IsSiteOnThisMac(other));
    }
}
