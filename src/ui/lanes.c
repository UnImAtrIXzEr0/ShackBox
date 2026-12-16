/* Labels in rows: see lanes.h */
#include "lanes.h"

int ui_lanes(int n, const int *cx, const int *w, const int *rank, int width, int lanes, int gap, int *x,
             int *lane)
{
    int placed = 0;

    for (int i = 0; i < n; i++)
        lane[i] = -2;                   /* not tried yet */
    for (int k = 0; k < n; k++) {
        int i = -1;

        for (int j = 0; j < n; j++)     /* the highest rank not tried */
            if (lane[j] == -2 && (i < 0 || rank[j] > rank[i]))
                i = j;
        x[i] = cx[i] - w[i] / 2;
        if (x[i] > width - w[i])
            x[i] = width - w[i];
        if (x[i] < 0)
            x[i] = 0;
        lane[i] = -1;
        for (int l = 0; l < lanes && lane[i] < 0; l++) {
            int clear = 1;

            for (int j = 0; j < n && clear; j++)
                if (lane[j] == l && x[i] < x[j] + w[j] + gap && x[j] < x[i] + w[i] + gap)
                    clear = 0;
            if (clear)
                lane[i] = l;
        }
        placed += lane[i] >= 0;
    }
    return placed;
}
