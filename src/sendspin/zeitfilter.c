#include "zeitfilter.h"

int64_t zf_fehler(int64_t t1, int64_t t2, int64_t t3, int64_t t4) { return ((t4 - t1) - (t3 - t2)) / 2; }

void zf_messung(struct zeitfilter *z, int64_t t1, int64_t t2, int64_t t3, int64_t t4)
{
    double m = (double)(((t2 - t1) + (t3 - t4)) / 2), fehler = (double)zf_fehler(t1, t2, t3, t4);
    double r = fehler * fehler * 0.25, dt = (double)(t4 - z->zuletzt), o, oo, od, dd, y, s, ko, kd;

    if ((z->anzahl && t4 <= z->zuletzt) || fehler <= 0) return;
    z->zuletzt = t4;
    if (!z->anzahl) { z->abstand = m; z->p_oo = r; z->gang = 0; z->anzahl = 1; return; }
    if (z->anzahl == 1) {
        z->gang = (m - z->abstand) / dt;
        z->p_dd = (z->p_oo + r) / (dt * dt);
        z->abstand = m; z->p_oo = r; z->anzahl = 2;
        return;
    }
    o = z->abstand + z->gang * dt;
    oo = z->p_oo + 2 * z->p_od * dt + z->p_dd * dt * dt;
    od = z->p_od + z->p_dd * dt;
    dd = z->p_dd + 1e-22 * dt;
    y = m - o;
    if (z->anzahl < 100) z->anzahl++;
    else if (y > 3 * fehler || y < -3 * fehler) { oo *= 4; od *= 4; dd *= 4; }
    s = oo + r;
    ko = oo / s;
    kd = od / s;
    z->abstand = o + ko * y;
    z->gang += kd * y;
    z->p_oo = oo - ko * oo;
    z->p_od = od - kd * oo;
    z->p_dd = dd - kd * od;
    z->mit_gang = z->gang * z->gang > 4 * z->p_dd;
}

int64_t zf_diff(const struct zeitfilter *z, int64_t t)
{
    double d = z->abstand + (z->mit_gang ? z->gang * (double)(t - z->zuletzt) : 0);
    return (int64_t)(d < 0 ? d - 0.5 : d + 0.5);
}
