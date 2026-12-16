/* The band scope's views (scope_view.c), as the settings keep them
 * (struct settings scope_view) and enum ui_scope_show numbers them: both
 * pictures, the spectrum, the waterfall, the 3D view. Picked from the
 * view popup (view_popup.h) by a touch on the view chip in the scope's
 * header, or stepped through by holding EXPD/SET. No LVGL: the host
 * tests run it (tests/test_scope_view.c). */
#ifndef UI_SCOPE_VIEW_H
#define UI_SCOPE_VIEW_H

#define SCOPE_VIEWS 4                   /* UI_SCOPE_SHOWS */

/* @v as a view: itself, or 0 (both) when it is none (a setting from a
 * file of another program, a popup tile out of range) */
int scope_view_valid(int v);
/* the view after @v (holding EXPD/SET): round again after the last */
int scope_view_next(int v);
/* its name, as the soft key and the chip show it: "SP+WF", "SPEC",
 * "WF", "3D" (a view that is none: "SP+WF") */
const char *scope_view_name(int v);

#endif
