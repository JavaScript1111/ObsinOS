#include "../include/hal.h"
#include "../include/mm.h"
#include "../include/rtl.h"
#include "mbedtls/entropy.h"
#include "mbedtls/entropy_poll.h"
#include <stdlib.h>
#include <time.h>

/* Mbed TLS uses the C allocator by default. Keep its allocations in the
 * kernel heap, not lwIP's 32 KiB protocol heap. */
void* malloc(size_t size) {
    return ExAllocatePool(size);
}

void* calloc(size_t count, size_t size) {
    if (size != 0 && count > SIZE_MAX / size) return NULL;
    return ExAllocatePool(count * size);
}

void free(void* ptr) {
    ExFreePool(ptr);
}

void* realloc(void* ptr, size_t size) {
    return ExReallocatePool(ptr, size);
}

int printf(const char* format, ...) {
    char buffer[512];
    va_list args;
    va_start(args, format);
    int length = vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    if (length > 0) HalPrintf("%s", buffer);
    return length;
}

static bool cpu_has_rdrand(void) {
    static int checked = 0;
    static bool available = false;
    if (checked) return available;
    uint32_t eax, ebx, ecx, edx;
    eax = 1;
    ecx = 0;
    __asm__ volatile("cpuid"
        : "+a"(eax), "=b"(ebx), "+c"(ecx), "=d"(edx));
    available = (ecx & (1U << 30)) != 0;
    checked = 1;
    return available;
}

static bool rdrand32(uint32_t* value) {
    uint8_t success;
    uint32_t word;
    __asm__ volatile(".byte 0x0f, 0xc7, 0xf0; setc %1"
        : "=a"(word), "=qm"(success)
        :
        : "cc");
    if (!success) return false;
    *value = word;
    return true;
}

/* mbedTLS's only enabled strong source. There is deliberately no fallback to
 * RDTSC, timer jitter, or a fixed seed. */
int mbedtls_hardware_poll(void* data, unsigned char* output, size_t len, size_t* olen) {
    UNUSED(data);
    if (!output || !olen || !cpu_has_rdrand()) return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    *olen = 0;
    for (size_t offset = 0; offset < len;) {
        uint32_t word = 0;
        bool ready = false;
        for (unsigned retry = 0; retry < 10; retry++) {
            if (rdrand32(&word)) { ready = true; break; }
        }
        if (!ready) return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
        size_t take = len - offset;
        if (take > sizeof(word)) take = sizeof(word);
        memcpy(output + offset, &word, take);
        offset += take;
    }
    *olen = len;
    return 0;
}

/* Mbed TLS keeps optional diagnostic self-test entry points in several objects;
 * their legacy rand() use is not part of the TLS RNG path. */
int rand(void) {
    uint32_t word = 0;
    return cpu_has_rdrand() && rdrand32(&word) ? (int)(word & 0x7fffffffU) : 0;
}

static bool valid_clock_date(const OBSIN_TIME* now) {
    static const uint8_t month_len[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (!HalClockIsValid() || now->year < 2020 || now->year > 2100 ||
        now->month < 1 || now->month > 12 || now->day < 1 ||
        now->hours > 23 || now->minutes > 59 || now->seconds > 60) return false;
    uint8_t max_day = month_len[now->month - 1];
    if (now->month == 2 && (now->year % 4 == 0) &&
        ((now->year % 100 != 0) || (now->year % 400 == 0))) max_day++;
    return now->day <= max_day;
}

/* Gregorian date to Unix seconds; the RTC is interpreted as UTC by this OS. */
static int64_t unix_days_from_civil(int64_t year, uint32_t month, uint32_t day) {
    year -= month <= 2;
    int64_t era = (year >= 0 ? year : year - 399) / 400;
    uint32_t yoe = (uint32_t)(year - era * 400);
    int32_t shifted_month = (int32_t)month + (month > 2 ? -3 : 9);
    uint32_t doy = (uint32_t)((153 * shifted_month + 2) / 5) + day - 1;
    uint32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int64_t)doe - 719468;
}

time_t time(time_t* out) {
    OBSIN_TIME now;
    HalClockGetTime(&now);
    if (!valid_clock_date(&now)) return (time_t)-1;
    int64_t epoch = unix_days_from_civil(now.year, now.month, now.day) * 86400 +
        (int64_t)now.hours * 3600 + (int64_t)now.minutes * 60 + now.seconds;
    if (out) *out = (time_t)epoch;
    return (time_t)epoch;
}

struct tm* gmtime_r(const time_t* input, struct tm* result) {
    if (!input || !result || *input < 0) return NULL;
    int64_t days = (int64_t)(*input / 86400);
    int64_t rem = (int64_t)(*input % 86400);
    int64_t z = days + 719468;
    int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    uint32_t doe = (uint32_t)(z - era * 146097);
    uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int64_t year = (int64_t)yoe + era * 400;
    uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    uint32_t mp = (5 * doy + 2) / 153;
    uint32_t day = doy - (153 * mp + 2) / 5 + 1;
    uint32_t month = (uint32_t)((int32_t)mp + (mp < 10 ? 3 : -9));
    year += month <= 2;

    result->tm_sec = (int)(rem % 60);
    result->tm_min = (int)((rem / 60) % 60);
    result->tm_hour = (int)(rem / 3600);
    result->tm_mday = (int)day;
    result->tm_mon = (int)month - 1;
    result->tm_year = (int)year - 1900;
    result->tm_wday = (int)((days + 4) % 7);
    if (result->tm_wday < 0) result->tm_wday += 7;
    result->tm_yday = (int)(days - unix_days_from_civil(year, 1, 1));
    result->tm_isdst = 0;
    return result;
}
