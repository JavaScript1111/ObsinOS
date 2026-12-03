#include "../include/hal.h"

#define CMOS_ADDR 0x70
#define CMOS_DATA 0x71

#define CMOS_SECONDS  0x00
#define CMOS_MINUTES  0x02
#define CMOS_HOURS    0x04
#define CMOS_DAY      0x07
#define CMOS_MONTH    0x08
#define CMOS_YEAR     0x09
#define CMOS_CENTURY  0x32
#define CMOS_STATUS_A 0x0A
#define CMOS_STATUS_B 0x0B

#define CMOS_BINARY_MODE       0x04
#define CMOS_TWENTY_FOUR_HOURS 0x02
#define CMOS_HOUR_IS_PM        0x80

static uint64_t g_boot_epoch_seconds = 0;
static bool g_clock_valid = false;

static uint8_t cmos_read(uint8_t reg) {
    HalOutPort8(CMOS_ADDR, reg);
    return HalInPort8(CMOS_DATA);
}

static bool bcd_valid(uint8_t value) {
    return (value & 0x0F) <= 9 && ((value >> 4) & 0x0F) <= 9;
}

static uint8_t cmos_bcd_or_bin(uint8_t raw, bool binary) {
    if (binary) return raw;
    return (uint8_t)(((raw >> 4) * 10) + (raw & 0x0F));
}

static bool leap_year(uint32_t year) {
    return (year % 4 == 0) && ((year % 100 != 0) || (year % 400 == 0));
}

static uint8_t month_days(uint32_t year, uint8_t month) {
    static const uint8_t days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) return 0;
    if (month == 2 && leap_year(year)) return 29;
    return days[month - 1];
}

/* Days since 1970-01-01, using the proleptic Gregorian calendar. */
static int64_t civil_days(int64_t year, uint32_t month, uint32_t day) {
    year -= month <= 2;
    int64_t era = (year >= 0 ? year : year - 399) / 400;
    uint32_t yoe = (uint32_t)(year - era * 400);
    int32_t shifted_month = (int32_t)month + (month > 2 ? -3 : 9);
    uint32_t doy = (153U * (uint32_t)shifted_month + 2) / 5 + day - 1;
    uint32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int64_t)doe - 719468;
}

static void civil_from_days(int64_t z, uint32_t* year, uint32_t* month, uint32_t* day) {
    z += 719468;
    int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    uint32_t doe = (uint32_t)(z - era * 146097);
    uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int64_t y = (int64_t)yoe + era * 400;
    uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    uint32_t mp = (5 * doy + 2) / 153;
    *day = doy - (153 * mp + 2) / 5 + 1;
    *month = (uint32_t)((int32_t)mp + (mp < 10 ? 3 : -9));
    y += *month <= 2;
    *year = (uint32_t)y;
}

static uint64_t clock_total_seconds(void) {
    return g_boot_epoch_seconds + HalGetTickCount() / 1000ULL;
}

static void current_calendar(uint32_t* year, uint32_t* month, uint32_t* day,
                             uint32_t* hour, uint32_t* minute, uint32_t* second) {
    uint64_t total = clock_total_seconds();
    uint64_t days = total / 86400ULL;
    uint64_t tod = total % 86400ULL;
    civil_from_days((int64_t)days, year, month, day);
    *hour = (uint32_t)(tod / 3600ULL);
    *minute = (uint32_t)((tod / 60ULL) % 60ULL);
    *second = (uint32_t)(tod % 60ULL);
}

void HalClockInit(void) {
    for (uint32_t i = 0; i < 10000; i++) {
        if ((cmos_read(CMOS_STATUS_A) & 0x80) == 0) break;
    }

    uint8_t status_b = cmos_read(CMOS_STATUS_B);
    bool binary = (status_b & CMOS_BINARY_MODE) != 0;
    uint8_t raw_seconds = cmos_read(CMOS_SECONDS);
    uint8_t raw_minutes = cmos_read(CMOS_MINUTES);
    uint8_t raw_hours = cmos_read(CMOS_HOURS);
    uint8_t raw_day = cmos_read(CMOS_DAY);
    uint8_t raw_month = cmos_read(CMOS_MONTH);
    uint8_t raw_year = cmos_read(CMOS_YEAR);
    uint8_t raw_century = cmos_read(CMOS_CENTURY);

    uint8_t hours = cmos_bcd_or_bin((uint8_t)(raw_hours & 0x7F), binary);
    if ((status_b & CMOS_TWENTY_FOUR_HOURS) == 0 && (raw_hours & CMOS_HOUR_IS_PM) != 0) {
        if (hours < 12) hours = (uint8_t)(hours + 12);
    } else if ((status_b & CMOS_TWENTY_FOUR_HOURS) == 0 && hours == 12) {
        hours = 0;
    }

    uint8_t century = 20;
    if (raw_century >= 0x19 && raw_century <= 0x21 && bcd_valid(raw_century))
        century = cmos_bcd_or_bin(raw_century, false);

    uint16_t year = (uint16_t)(century * 100 + cmos_bcd_or_bin(raw_year, binary));
    uint8_t seconds = cmos_bcd_or_bin(raw_seconds, binary);
    uint8_t minutes = cmos_bcd_or_bin(raw_minutes, binary);
    uint8_t day = cmos_bcd_or_bin(raw_day, binary);
    uint8_t month = cmos_bcd_or_bin(raw_month, binary);

    bool valid_encoding = binary ||
        (bcd_valid(raw_seconds) && bcd_valid(raw_minutes) &&
         bcd_valid((uint8_t)(raw_hours & 0x7F)) && bcd_valid(raw_day) &&
         bcd_valid(raw_month) && bcd_valid(raw_year));
    g_clock_valid = valid_encoding && year >= 2020 && year <= 2100 &&
        seconds <= 59 && minutes <= 59 && hours <= 23 && month >= 1 && month <= 12 &&
        day >= 1 && day <= month_days(year, month);

    if (!g_clock_valid) {
        /* Keep a usable desktop clock, but TLS time() will reject this fallback. */
        seconds = 0; minutes = 0; hours = 12; day = 1; month = 1; year = 2026;
    }
    g_boot_epoch_seconds = (uint64_t)civil_days(year, month, day) * 86400ULL +
        (uint64_t)hours * 3600ULL + (uint64_t)minutes * 60ULL + seconds;

    HalPrintf("[HAL] CMOS RTC initialized: %04u-%02u-%02u %02u:%02u:%02u (%s)\n",
              year, month, day, hours, minutes, seconds, g_clock_valid ? "valid" : "untrusted");
}

bool HalClockIsValid(void) {
    return g_clock_valid;
}

uint8_t HalClockSeconds(void) {
    return (uint8_t)(clock_total_seconds() % 60ULL);
}

uint8_t HalClockMinutes(void) {
    return (uint8_t)((clock_total_seconds() / 60ULL) % 60ULL);
}

uint8_t HalClockHours(void) {
    return (uint8_t)((clock_total_seconds() / 3600ULL) % 24ULL);
}

uint8_t HalClockDay(void) {
    uint32_t year, month, day, hour, minute, second;
    current_calendar(&year, &month, &day, &hour, &minute, &second);
    UNUSED(year); UNUSED(month); UNUSED(hour); UNUSED(minute); UNUSED(second);
    return (uint8_t)day;
}

uint8_t HalClockMonth(void) {
    uint32_t year, month, day, hour, minute, second;
    current_calendar(&year, &month, &day, &hour, &minute, &second);
    UNUSED(year); UNUSED(day); UNUSED(hour); UNUSED(minute); UNUSED(second);
    return (uint8_t)month;
}

uint16_t HalClockYear(void) {
    uint32_t year, month, day, hour, minute, second;
    current_calendar(&year, &month, &day, &hour, &minute, &second);
    UNUSED(month); UNUSED(day); UNUSED(hour); UNUSED(minute); UNUSED(second);
    return (uint16_t)year;
}

void HalClockGetTime(OBSIN_TIME* out) {
    if (!out) return;
    uint32_t year, month, day, hour, minute, second;
    current_calendar(&year, &month, &day, &hour, &minute, &second);
    out->seconds = (uint8_t)second;
    out->minutes = (uint8_t)minute;
    out->hours = (uint8_t)hour;
    out->day = (uint8_t)day;
    out->month = (uint8_t)month;
    out->year = (uint16_t)year;
}
