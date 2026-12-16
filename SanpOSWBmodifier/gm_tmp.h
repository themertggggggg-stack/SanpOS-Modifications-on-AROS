enum { G_GEAR = 1, G_RESTART, G_BACK, G_FWD, G_X, G_PLUS, G_AIR, G_SCAN, G_EYE, G_TODAY };

static int GMask(int k, float u, float v)
{
    float rho = sqrtf(u * u + v * v), ang = atan2f(v, u), uc, a;
    switch (k)
    {
    case G_GEAR:
        if (rho < 0.42f) return 0;
        if (rho <= 0.68f) return 1;
        if (rho > 0.95f) return 0;
        a = fmodf(ang + 6.2831853f, 0.7853982f);
        return a < 0.40f;
    case G_RESTART:
        if (rho >= 0.58f && rho <= 0.82f && !(ang > -1.6f && ang < -0.15f)) return 1;
        return (u >= 0.05f && u <= 0.62f && fabsf(v + 0.70f) <= (0.62f - u) * 0.62f);
    case G_BACK:
    case G_FWD:
        if (k == G_FWD) u = -u;
        if (fabsf(v) > 0.7f) return 0;
        uc = -0.45f + 0.8f * fabsf(v);
        return fabsf(u - uc) <= 0.16f;
    case G_X:
        return fabsf(u) <= 0.7f && fabsf(v) <= 0.7f && (fabsf(u - v) <= 0.15f || fabsf(u + v) <= 0.15f);
    case G_PLUS:
        return (fabsf(u) <= 0.13f && fabsf(v) <= 0.75f) || (fabsf(v) <= 0.13f && fabsf(u) <= 0.75f);
    case G_AIR:                                                   /* airplane, nose up, swept wings */
    {
        float x = fabsf(u);
        if (x <= 0.11f && v >= -0.92f && v <= 0.80f) return 1;
        if (x <= 0.92f && v >= -0.22f + 0.78f * x && v <= 0.12f + 0.78f * x) return 1;      /* wings */
        if (x <= 0.42f && v >= 0.52f + 0.55f * x && v <= 0.78f + 0.55f * x) return 1;       /* tail */
        return 0;
    }
    case G_SCAN:                                                  /* magnifier */
    {
        float dx = u + 0.15f, dy = v + 0.15f, r = sqrtf(dx * dx + dy * dy);
        if (r >= 0.36f && r <= 0.56f) return 1;
        return (u > 0.22f && u < 0.88f && fabsf(u - v) <= 0.17f);
    }
    case G_EYE:
    {
        float e = (u / 0.95f) * (u / 0.95f) + (v / 0.55f) * (v / 0.55f);
        if (e <= 1.0f && e >= 0.55f) return 1;
        return rho <= 0.26f;
    }
    case G_TODAY:                                                 /* calendar page */
    {
        float x = fabsf(u), y = v + 0.05f;
        if (x <= 0.82f && fabsf(y) <= 0.74f && !(x < 0.64f && fabsf(y) < 0.56f)) return 1;
        if (x <= 0.82f && y >= -0.50f && y <= -0.30f) return 1;
        return (x <= 0.14f && y >= 0.05f && y <= 0.30f) || (fabsf(u - 0.35f) <= 0.14f && y >= 0.05f && y <= 0.30f) || (fabsf(u + 0.35f) <= 0.14f && y >= 0.05f && y <= 0.30f);
    }
    }
    return 0;
}

