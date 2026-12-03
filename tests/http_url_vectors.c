#include <assert.h>
#include <string.h>
#include "../src/net/http_url.h"

static void test_valid_urls(void) {
    HTTP_URL url;
    assert(HttpUrlParse("https://Example.COM:8443/search?q=obsinos#top", &url));
    assert(url.tls && url.port == 8443);
    assert(strcmp(url.host, "Example.COM") == 0);
    assert(strcmp(url.path, "/search?q=obsinos") == 0);

    assert(HttpUrlParse("http://example.com?x=1", &url));
    assert(!url.tls && url.port == 80 && strcmp(url.path, "/?x=1") == 0);
    assert(HttpUrlParse("https://example.com", &url));
    assert(url.tls && url.port == 443 && strcmp(url.path, "/") == 0);
    assert(HttpUrlParse("http://127.0.0.1:8080/", &url));
    assert(url.port == 8080);
}

static void test_url_resolution(void) {
    char resolved[512];
    assert(HttpUrlResolve("https://example.com/a/b/page.html", "../next?x=1", resolved, sizeof(resolved)));
    assert(strcmp(resolved, "https://example.com/a/next?x=1") == 0);
    assert(HttpUrlResolve("https://example.com/a/b/page.html?old=1", "/login", resolved, sizeof(resolved)));
    assert(strcmp(resolved, "https://example.com/login") == 0);
    assert(HttpUrlResolve("http://example.com:8080/a/page", "?q=2", resolved, sizeof(resolved)));
    assert(strcmp(resolved, "http://example.com:8080/a/page?q=2") == 0);
    assert(HttpUrlResolve("https://example.com/a/page", "//cdn.example.org/img.png", resolved, sizeof(resolved)));
    assert(strcmp(resolved, "https://cdn.example.org/img.png") == 0);
    assert(HttpUrlResolve("https://example.com/a/b/page.html", "../images/", resolved, sizeof(resolved)));
    assert(strcmp(resolved, "https://example.com/a/images/") == 0);
    assert(HttpUrlResolve("https://example.com/a/b/page.html", "./", resolved, sizeof(resolved)));
    assert(strcmp(resolved, "https://example.com/a/b/") == 0);
    assert(HttpUrlResolve("https://example.com/a/b/page.html", "../../", resolved, sizeof(resolved)));
    assert(strcmp(resolved, "https://example.com/") == 0);
    assert(!HttpUrlResolve("https://example.com/", "http://bad host/", resolved, sizeof(resolved)));
    assert(!HttpUrlResolve("https://example.com/", "javascript:alert(1)", resolved, sizeof(resolved)));
    assert(!HttpUrlResolve("https://example.com/", "ftp://example.org/file", resolved, sizeof(resolved)));
}

static void test_invalid_urls(void) {
    HTTP_URL url;
    assert(!HttpUrlParse(NULL, &url));
    assert(!HttpUrlParse("ftp://example.com/", &url));
    assert(!HttpUrlParse("https:///no-host", &url));
    assert(!HttpUrlParse("http://user@example.com/", &url));
    assert(!HttpUrlParse("http://example..com/", &url));
    assert(!HttpUrlParse("http://-bad.example/", &url));
    assert(!HttpUrlParse("http://example.com:0/", &url));
    assert(!HttpUrlParse("http://example.com:65536/", &url));
    assert(!HttpUrlParse("http://example.com:abc/", &url));
    assert(!HttpUrlParse("http://[2001:db8::1]/", &url));
    assert(!HttpUrlParse("http://example.com/a b", &url));
}

int main(void) {
    test_valid_urls();
    test_url_resolution();
    test_invalid_urls();
    return 0;
}
