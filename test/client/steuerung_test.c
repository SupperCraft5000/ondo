/* steuerung_test: feste Beispiele. steuerung_test HOST ID: echte Abfrage (nur lesend). */
#include <winsock2.h>
#include <stdio.h>
#include <string.h>
#include "../../src/steuerung.h"
int main(int c, char **v)
{
    static struct steuerung s = {.m = PTHREAD_MUTEX_INITIALIZER, .id = "x"};
    static volatile int ende;
    char strom[64] = "", k[600];
    size_t i;
    const char *j = "{\"id\":1,\"result\":{\"server\":{\"groups\":[{\"clients\":[{\"id\":\"a\"}],\"stream_id\":\"q\"},"
        "{\"clients\":[{\"id\":\"b\"},{\"id\":\"x\"}],\"stream_id\":\"s\\/1\"}],\"streams\":[{\"id\":\"q\",\"status\":\"idle\"},"
        "{\"id\":\"s/1\",\"properties\":{\"canControl\":true,\"metadata\":{\"artist\":[\"A, B\",\"\\u00c4\"],\"title\":\"T \\\"1\\\" \\ud83d\\ude00\"}},\"status\":\"playing\"}]}}}";
    steuerung_status(&s, j, strom, sizeof strom);
    if (strcmp(strom, "s/1") || !s.spielt || !s.steuerbar || strcmp(s.interpret, "A, B, \xc3\x84") || strcmp(s.titel, "T \"1\" \xf0\x9f\x98\x80")) {
        printf("FEHLER %s|%s|%s\n", strom, s.titel, s.interpret); return 1;
    }
    for (i = 0; i < strlen(j); i++) { memcpy(k, j, i); k[i] = 0; steuerung_status(&s, k, strom, sizeof strom); }
    puts("OK Steuerung");
    if (c > 2) {
        WSADATA w; pthread_t t;
        WSAStartup(0x202, &w); SetConsoleOutputCP(65001);
        s.host = v[1]; s.id = v[2]; s.ende = &ende;
        pthread_create(&t, NULL, steuerung_thread, &s); Sleep(2500);
        printf("spielt %d | %s | %s\n", s.spielt, s.titel, s.interpret);
    }
    return 0;
}
