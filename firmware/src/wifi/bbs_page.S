/* The BBS's web page, wifi/bbs_page.html, in APP.BIN as bbs_page[] ..
 * bbs_page_end[] (web.c, GET /bbs). The Makefile rebuilds this when it
 * changes. */
    .section .rodata.bbs_page, "a"
    .global bbs_page, bbs_page_end
bbs_page:
    .incbin "wifi/bbs_page.html"
bbs_page_end:
