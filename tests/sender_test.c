#include <stdio.h>
#include <string.h>
#include "../src/sender.h"
static int failures=0, total=0;
static void test(const char *msg,const char *expected) {
    char out[255]; int ok=spam_sender(msg,out); ++total;
    if((expected && (!ok || strcmp(expected,out))) || (!expected && ok)) {
        ++failures; printf("FAIL case %d: got %s\n",total,ok?out:"<rejected>");
    }
}
int main(void) {
    test("From: Spam@Example.COM\r\nSubject: test\r\n\r\nbody", "spam@example.com");
    test("From: Alice <spam@example.com>\r\n\r\n", "spam@example.com");
    test("fRoM:\r\n\t\"Smith, Alice\" <spam@example.com>\r\n\r\n", "spam@example.com");
    test("From: (note (nested)) Alice <spam@example.com> (comment)\n\n", "spam@example.com");
    test("From: =?UTF-8?B?44OG44K544OI?= <spam@example.com>\r\n\r\n", "spam@example.com");
    test("From: x+y=z@example.com\n\n", "x+y=z@example.com");
    test("From: spam@example.com\n\nFrom: other@example.com", "spam@example.com");
    test("Subject: test\n\nFrom: spam@example.com",NULL);
    test("From: a@example.com\nFrom: b@example.com\n\n",NULL);
    test("From: a@example.com, b@example.com\n\n",NULL);
    test("From: A <a@example.com>, B <b@example.com>\n\n",NULL);
    test("From: a@example.com.evil\n\n","a@example.com.evil");
    test("From: \"a@example.com\" <b@example.com>\n\n","b@example.com");
    test("From: a@example.com <b@example.com>\n\n",NULL);
    test("From: A <a@example.com> trailing\n\n",NULL);
    test("From: A <a@example.com\n\n",NULL);
    test("From: A a@example.com>\n\n",NULL);
    test("From: \"bad <a@example.com>\n\n",NULL);
    test("From: (bad a@example.com\n\n",NULL);
    test("From: <a@-example.com>\n\n",NULL);
    test("From: <a@example-.com>\n\n",NULL);
    test("From: <a@example..com>\n\n",NULL);
    test("From: <a..b@example.com>\n\n",NULL);
    test("From: <.a@example.com>\n\n",NULL);
    test("From: <a.@example.com>\n\n",NULL);
    test("From: <a@example.com>\nFrom: a@example.com\n\n",NULL);
    test("From: group: a@example.com;\n\n",NULL);
    test("From: \"quoted local\"@example.com\n\n",NULL);
    test("From: a@[127.0.0.1]\n\n",NULL);
    test("From: <a@example.com> <b@example.com>\n\n",NULL);
    test(NULL,NULL);
    char big[70000]; memset(big,'x',sizeof(big));
    memcpy(big,"From: ",6); big[sizeof(big)-1]=0; test(big,NULL);
    char largebody[70000]="From: a@example.com\r\n\r\n";
    memset(largebody+strlen(largebody),'x',65000); largebody[69999]=0;
    test(largebody,"a@example.com");
    printf("Sender tests: %d passed, %d failed\n",total-failures,failures);
    return failures?1:0;
}
