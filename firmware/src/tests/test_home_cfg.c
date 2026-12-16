/* home_cfg.c: HOME.CSV's settings and codes, lines refused, the URLs and
 * their masking for the log */
#include "host.h"
#include "../app/home_cfg.c"

static struct home_cfg c;

static const char sample[] =
    "# HOME.CSV for the tests\r\n"
    "#pin,4711\r\n"
    "#lockout,5,30\r\n"
    "#freq,145.525\r\n"
    "#mqtt,192.168.1.10,1884,user,pa,ss\r\n"
    "#client,radio-1\r\n"
    "code,name,type,target,payload\r\n"
    "\r\n"
    "11,Porch on,GET,http://192.168.1.20/relay/0?turn=on,\r\n"
    " 12 , Porch off , get , http://192.168.1.20/relay/0?turn=off \r\n"
    "21,Lamp,POST,http://192.168.1.10:8123/api/webhook/abc-123,{\"on\":1,\"level\":50}\r\n"
    "3a,Fan on,MQTT,home/fan/set,ON\r\n"
    "99,Bad type,PUT,http://192.168.1.20/,\r\n"
    "98,Wildcard,MQTT,home/+/set,ON\r\n"
    "97,Secure,GET,https://192.168.1.20/,\r\n"
    "11,Twice,GET,http://192.168.1.20/x,\r\n"
    "1*,Star,GET,http://192.168.1.20/x,\r\n"
    "123456789,Too long,GET,http://192.168.1.20/x,\r\n"
    ",No code,GET,http://192.168.1.20/x,\r\n"
    "40,,GET,http://192.168.1.20/x,\r\n"
    "41,A name much too long,GET,http://192.168.1.20/x,\r\n"
    "42,No target,MQTT,,ON\r\n"
    "#pin,12\r\n";

static void test_sample(void)
{
    int bad, first;

    CHECK_EQ(home_cfg_parse(sample, &c, &bad, &first), 4);
    CHECK_EQ(bad, 11);
    CHECK_EQ(first, 13);                /* 99,Bad type */
    CHECK_STR(c.pin, "4711");           /* "#pin,12" too short: the first kept */
    CHECK_EQ(c.lock_n, 5);
    CHECK_EQ(c.lock_min, 30);
    CHECK_EQ(c.freq_hz, 145525000);
    CHECK_STR(c.mqtt_host, "192.168.1.10");
    CHECK_EQ(c.mqtt_port, 1884);
    CHECK_STR(c.mqtt_user, "user");
    CHECK_STR(c.mqtt_pass, "pa,ss");
    CHECK_STR(c.client, "radio-1");
    CHECK_STR(c.e[0].code, "11");
    CHECK_STR(c.e[0].name, "Porch on");
    CHECK_EQ(c.e[0].type, HOME_GET);
    CHECK_STR(c.e[0].target, "http://192.168.1.20/relay/0?turn=on");
    CHECK_STR(c.e[0].payload, "");
    CHECK_STR(c.e[1].code, "12");
    CHECK_STR(c.e[1].name, "Porch off");
    CHECK_STR(c.e[1].target, "http://192.168.1.20/relay/0?turn=off");
    CHECK_EQ(c.e[2].type, HOME_POST);
    CHECK_STR(c.e[2].payload, "{\"on\":1,\"level\":50}");
    CHECK_STR(c.e[3].code, "3A");
    CHECK_EQ(c.e[3].type, HOME_MQTT);
    CHECK_STR(c.e[3].target, "home/fan/set");
    CHECK_STR(c.e[3].payload, "ON");
    CHECK_EQ(home_cfg_find(&c, "21"), 2);
    CHECK_EQ(home_cfg_find(&c, "3A"), 3);
    CHECK_EQ(home_cfg_find(&c, "2"), -1);
    CHECK_EQ(home_cfg_find(&c, "99"), -1);
    CHECK_STR(home_type_name(HOME_POST), "POST");
}

static void test_defaults(void)
{
    int bad, first;

    CHECK_EQ(home_cfg_parse("", &c, &bad, &first), 0);
    CHECK_EQ(bad, 0);
    CHECK_EQ(first, 0);
    CHECK_STR(c.pin, "");
    CHECK_EQ(c.lock_n, HOME_LOCK_N);
    CHECK_EQ(c.lock_min, HOME_LOCK_MIN);
    CHECK_EQ(c.freq_hz, 0);
    CHECK_STR(c.mqtt_host, "");
    CHECK_STR(c.client, HOME_CLIENT_DEFAULT);
    /* a broker with neither port nor user; a comment like a setting; \n only */
    CHECK_EQ(home_cfg_parse("#mqtt,broker.lan\n#note, this is a comment\n#freq,7.074\n#lockout,0,5\n"
                            "#mqtt,192.168.1.10,1883,,secret\n", &c, &bad, &first), 0);
    CHECK_STR(c.mqtt_host, "broker.lan");
    CHECK_EQ(c.mqtt_port, 1883);
    CHECK_STR(c.mqtt_user, "");
    CHECK_EQ(c.freq_hz, 7074000);
    CHECK_EQ(bad, 2);                   /* lockout 0; a password without a user */
    CHECK_EQ(first, 4);
    /* the 17th code is one too many */
    {
        static char text[2048];
        int n = 0;

        for (int i = 0; i < HOME_N + 1; i++)
            n += format(text + n, sizeof text - n, "%d,Light %d,MQTT,home/l%d,ON\n", 10 + i, i, i);
        CHECK_EQ(home_cfg_parse(text, &c, &bad, &first), HOME_N);
        CHECK_EQ(bad, 1);
        CHECK_EQ(first, HOME_N + 1);
    }
}

static void test_url(void)
{
    struct home_url u;
    char t[80];

    CHECK_EQ(home_url_parse("http://192.168.1.20/relay/0?turn=on", &u), 0);
    CHECK_STR(u.host, "192.168.1.20");
    CHECK_EQ(u.ip, 0xC0A80114);
    CHECK_EQ(u.port, 80);
    CHECK_STR(u.path, "/relay/0?turn=on");
    CHECK_EQ(home_url_parse("HTTP://hub.lan:8123", &u), 0);
    CHECK_STR(u.host, "hub.lan");
    CHECK_EQ(u.ip, 0);
    CHECK_EQ(u.port, 8123);
    CHECK_STR(u.path, "");
    CHECK_EQ(home_url_parse("http://10.0.0.5?x=1", &u), 0);
    CHECK_STR(u.path, "?x=1");
    CHECK_EQ(home_url_parse("https://10.0.0.5/", &u), -2);
    CHECK_EQ(home_url_parse("ftp://10.0.0.5/", &u), -1);
    CHECK_EQ(home_url_parse("http://", &u), -1);
    CHECK_EQ(home_url_parse("http://10.0.0.5:0/", &u), -1);
    CHECK_EQ(home_url_parse("http://10.0.0.5:65536/", &u), -1);
    CHECK_EQ(home_url_parse("http://10.0.0.5/a b", &u), -1);
    CHECK_EQ(home_url_parse("http://user@10.0.0.5/", &u), -1);
    CHECK_EQ(home_ip_parse("192.0.2.1"), 0xC0000201);
    CHECK_EQ(home_ip_parse("192.0.2"), 0);
    CHECK_EQ(home_ip_parse("192.0.2.256"), 0);
    CHECK_EQ(home_ip_parse("192.0.2.1.5"), 0);
    CHECK_EQ(home_ip_parse("hub.lan"), 0);
    home_mask_url("http://192.168.1.10:8123/api/webhook/SECRET-ID", t, sizeof t);
    CHECK_STR(t, "http://192.168.1.10:8123/...");
    home_mask_url("http://192.168.1.20", t, sizeof t);
    CHECK_STR(t, "http://192.168.1.20:80");
    home_mask_url("nonsense", t, sizeof t);
    CHECK_STR(t, "(not an http:// URL)");
}

int main(void)
{
    test_sample();
    test_defaults();
    test_url();
    return check_done("test_home_cfg");
}
