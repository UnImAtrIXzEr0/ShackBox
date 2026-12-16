/* The web page, wifi/web_page.html, in APP.BIN as web_page[] ..
 * web_page_end[] (web.c); the hotspot's, wifi/hotspot_page.html, as
 * hotspot_page[] .. hotspot_page_end[]. The Makefile rebuilds this when
 * either changes. */
    .section .rodata.web_page, "a"
    .global web_page, web_page_end
web_page:
    .incbin "wifi/web_page.html"
web_page_end:
    .global hotspot_page, hotspot_page_end
hotspot_page:
    .incbin "wifi/hotspot_page.html"
hotspot_page_end:
