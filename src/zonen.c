#include "zonen.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define USA ",M3.2.0,M11.1.0"
/* Nach Uhrzeit sortiert, von West nach Ost. Gespeichert wird der Name: Eintraege duerfen dazukommen, aber nicht umbenannt werden. */
const struct zone zonen[ZONEN] = {
    {"Honolulu", "HST10"}, {"Anchorage", "AKST9AKDT" USA}, {"Los Angeles", "PST8PDT" USA}, {"Phoenix", "MST7"},
    {"Denver", "MST7MDT" USA}, {"Mexico City", "CST6"}, {"Chicago", "CST6CDT" USA}, {"Bogota", "<-05>5"},
    {"New York", "EST5EDT" USA}, {"Halifax", "AST4ADT" USA}, {"St. John's", "NST3:30NDT" USA}, {"Buenos Aires", "<-03>3"},
    {"Azores", "<-01>1<+00>,M3.5.0/0,M10.5.0/1"}, {"UTC", "UTC0"}, {"London", "GMT0BST,M3.5.0/1,M10.5.0"}, {"Lagos", "WAT-1"},
    {"Berlin", "CET-1CEST,M3.5.0,M10.5.0/3"}, {"Johannesburg", "SAST-2"}, {"Athens", "EET-2EEST,M3.5.0/3,M10.5.0/4"}, {"Istanbul", "<+03>-3"},
    {"Dubai", "<+04>-4"}, {"Karachi", "PKT-5"}, {"Delhi", "IST-5:30"}, {"Dhaka", "<+06>-6"},
    {"Bangkok", "<+07>-7"}, {"Singapore", "<+08>-8"}, {"Tokyo", "JST-9"}, {"Darwin", "ACST-9:30"},
    {"Adelaide", "ACST-9:30ACDT,M10.1.0,M4.1.0/3"}, {"Brisbane", "AEST-10"}, {"Sydney", "AEST-10AEDT,M10.1.0,M4.1.0/3"},
    {"Auckland", "NZST-12NZDT,M9.5.0,M4.1.0/3"},
};

int zone_nummer(const char *name)
{
    int i;
    for (i = 0; i < ZONEN; i++) if (!strcmp(name, zonen[i].name)) return i;
    return -1;
}

void zone_setzen(const char *name)
{
#ifndef _WIN32
    int n = zone_nummer(name);
    setenv("TZ", zonen[n < 0 ? zone_nummer("Berlin") : n].regel, 1);
    tzset();
#else
    (void)name;
#endif
}
