// =====================================================================
//  TURBO RACER  -  C++ & GLUT (classic OpenGL) racing game
//  Build (Linux):   g++ turbo_racer.cpp -o turbo_racer -lglut -lGLU -lGL
//  Build (Windows): g++ turbo_racer.cpp -o turbo_racer -lfreeglut -lopengl32 -lglu32
//  Build (macOS):   g++ turbo_racer.cpp -o turbo_racer -framework GLUT -framework OpenGL
//
//  Controls: W/A/S/D or Arrows drive, P pause. Menus show their own keys.
//  Earning: finish a race in the TOP 3 to earn coins (1st 2000, 2nd 1200, 3rd 700;
//           Neon Canyon pays +50%). Spend coins in the Garage on cars & upgrades.
// =====================================================================
#ifdef __APPLE__
#include <GLUT/glut.h>
#else
#include <GL/glut.h>
#endif
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <vector>
#include <algorithm>
using namespace std;

const float PI = 3.14159265f;
int W = 1100, H = 700;
float T = 0;
struct V { float x, y; };

// ------------------------------------------------------------ game data
struct CarType { const char* name; float spd, acc, hnd; int price; float c[3]; };
CarType CT[5] = {
    {"Rookie GT",   280, 200, 2.2f,     0, {0.95f, 0.25f, 0.25f}},
    {"Street Viper",320, 240, 2.5f,  2500, {0.20f, 0.85f, 0.30f}},
    {"Apex RS",     360, 280, 2.7f,  6000, {0.20f, 0.50f, 1.00f}},
    {"Thunder X",   400, 320, 2.9f, 12000, {1.00f, 0.60f, 0.10f}},
    {"Phantom",     440, 360, 3.1f, 25000, {0.70f, 0.30f, 1.00f}}};
int coins = 5000, owned[5] = {1, 0, 0, 0, 0}, lvl[5][2] = {}, sel = 0, view = 0;
const int REWARD[3] = {2000, 1200, 700};   // coins for 1st, 2nd, 3rd
const int LAPS = 3, MAXLVL = 5, NC = 6, NMAP = 3;      // NC = cars per race, NMAP = tracks
const int MAPMULT[3] = {10, 15, 20};                    // coin multiplier per track (x/10)
const char* DIFFN[3] = {"EASY", "NORMAL", "HARD"};
const float DIFFSPD[3] = {.93f, 1.f, 1.07f};            // AI speed per difficulty
const int DIFFPAY[3] = {8, 10, 13};                     // payout per difficulty (x/10)
int diff = 1; float rec[3] = {0, 0, 0};                 // lap records per track
float effSpd(int i) { return CT[i].spd * (1 + 0.07f * lvl[i][0]); }
float effAcc(int i) { return CT[i].acc * (1 + 0.08f * lvl[i][0]); }
float effHnd(int i) { return CT[i].hnd * (1 + 0.06f * lvl[i][1]); }
int upCost(int i, int t) { return 400 * (lvl[i][t] + 1) * (i + 1); }

void save() {
    FILE* f = fopen("turbo_racer.sav", "wb"); if (!f) return;
    fwrite(&coins, sizeof coins, 1, f); fwrite(owned, sizeof owned, 1, f);
    fwrite(lvl, sizeof lvl, 1, f); fwrite(&sel, sizeof sel, 1, f); fwrite(rec, sizeof rec, 1, f); fclose(f);
}
void load() {
    FILE* f = fopen("turbo_racer.sav", "rb"); if (!f) return;
    size_t r = fread(&coins, sizeof coins, 1, f); r += fread(owned, sizeof owned, 1, f);
    r += fread(lvl, sizeof lvl, 1, f); r += fread(&sel, sizeof sel, 1, f); r += fread(rec, sizeof rec, 1, f); (void)r; fclose(f);
}

// ------------------------------------------------------------ maps
struct Map {
    const char* name; const char* desc;
    vector<V> cp, pts, nr; float w, x0, x1, y0, y1;
    float col[5][3];   // 0 ground, 1 road, 2 kerb A, 3 kerb B, 4 scenery
};
Map maps[NMAP];
vector<V> P, NR; int N = 0, curMap = 0;
struct Deco { float x, y, r; };
vector<Deco> deco;
void C(float* d, float r, float g, float b) { d[0] = r; d[1] = g; d[2] = b; }

void buildMap(Map& m) {
    int n = m.cp.size(); m.pts.clear(); m.nr.clear();
    for (int i = 0; i < n; i++) for (int s = 0; s < 20; s++) {      // Catmull-Rom spline
        float t = s / 20.f, t2 = t * t, t3 = t2 * t;
        V a = m.cp[(i + n - 1) % n], b = m.cp[i], c = m.cp[(i + 1) % n], d = m.cp[(i + 2) % n];
        m.pts.push_back({0.5f * (2 * b.x + (c.x - a.x) * t + (2 * a.x - 5 * b.x + 4 * c.x - d.x) * t2 + (3 * b.x - a.x - 3 * c.x + d.x) * t3),
                         0.5f * (2 * b.y + (c.y - a.y) * t + (2 * a.y - 5 * b.y + 4 * c.y - d.y) * t2 + (3 * b.y - a.y - 3 * c.y + d.y) * t3)});
    }
    int M = m.pts.size(); m.x0 = m.y0 = 1e9f; m.x1 = m.y1 = -1e9f;
    for (int i = 0; i < M; i++) {
        V p = m.pts[(i + M - 1) % M], q = m.pts[(i + 1) % M];
        float dx = q.x - p.x, dy = q.y - p.y, l = sqrtf(dx * dx + dy * dy) + 1e-6f;
        m.nr.push_back({-dy / l, dx / l});
        m.x0 = min(m.x0, m.pts[i].x); m.x1 = max(m.x1, m.pts[i].x);
        m.y0 = min(m.y0, m.pts[i].y); m.y1 = max(m.y1, m.pts[i].y);
    }
}
void initMaps() {
    Map& a = maps[0]; a.name = "Sunset Circuit"; a.desc = "Fast sweeping bends"; a.w = 110;
    a.cp = {{0,-300},{400,-300},{700,-100},{600,250},{250,400},{-100,250},{-400,350},{-750,150},{-700,-200},{-400,-350}};
    C(a.col[0], .13f, .50f, .20f); C(a.col[1], .24f, .24f, .28f); C(a.col[2], .92f, .15f, .15f);
    C(a.col[3], .96f, .96f, .96f); C(a.col[4], .05f, .32f, .10f);
    Map& b = maps[1]; b.name = "Neon Canyon"; b.desc = "Night race, tight zig-zags  (+50% coins)"; b.w = 96;
    b.cp = {{0,-400},{500,-400},{800,-150},{500,0},{800,250},{450,450},{0,300},{-300,500},{-750,350},{-600,0},{-850,-250},{-450,-420}};
    C(b.col[0], .03f, .02f, .09f); C(b.col[1], .11f, .11f, .19f); C(b.col[2], .0f, .9f, 1.f);
    C(b.col[3], 1.f, .1f, .75f); C(b.col[4], .5f, .2f, 1.f);
    Map& d = maps[2]; d.name = "Dune Rally"; d.desc = "Dusty desert, long straights  (+100% coins)"; d.w = 100;
    d.cp = {{0,-350},{450,-350},{800,-250},{850,50},{600,200},{650,450},{300,500},{50,300},{-250,450},{-650,400},{-850,100},{-650,-150},{-800,-350},{-450,-450}};
    C(d.col[0], .85f, .62f, .32f); C(d.col[1], .30f, .27f, .26f); C(d.col[2], 1.f, .5f, .1f);
    C(d.col[3], .95f, .92f, .85f); C(d.col[4], .50f, .35f, .18f);
    buildMap(a); buildMap(b); buildMap(d);
}
void setMap(int m) {
    curMap = m; P = maps[m].pts; NR = maps[m].nr; N = P.size(); Map& M = maps[m];
    deco.clear(); srand(m * 77 + 3); float hw = M.w / 2 + 70;
    while (deco.size() < 220) {
        float x = M.x0 - 350 + rand() % (int)(M.x1 - M.x0 + 700), y = M.y0 - 350 + rand() % (int)(M.y1 - M.y0 + 700);
        bool ok = true;
        for (auto& p : P) { float dx = p.x - x, dy = p.y - y; if (dx * dx + dy * dy < hw * hw) { ok = false; break; } }
        if (ok) deco.push_back({x, y, 10.f + rand() % 18});
    }
}

// ------------------------------------------------------------ cars
struct Car { V p; float a, sp, maxsp, acc, hnd, str, off, prog; int idx, lap, finOrd; bool fin; float c[3], finTime, lane, lapStart; };
Car cars[NC];
const char* NAMES[NC] = {"YOU", "Blaze", "Rocket", "Drift", "Viper", "Nova"};
const float AIC[NC - 1][3] = {{1, .85f, .1f}, {.1f, .9f, .95f}, {1, .35f, .7f}, {.5f, 1, .3f}, {.92f, .92f, .92f}};
struct Pt { V p, v; float life; bool dirt; };
vector<Pt> parts, skids;
enum { MENU, MAPSEL, GARAGE, COUNT, RACE, RESULT } st = MENU;
float cd, raceTime, fd, zoom = 1, camx, camy; int finCount, lastRank, lastEarn, mult = 10, ordr[NC];
bool K[256], SK[4]; char msg[80] = ""; float msgT = 0;
float bestLap = 0; bool paused = false, newRec = false; int recBonus = 0;
float rf(float a, float b) { return a + (b - a) * rand() / RAND_MAX; }

float key(int i) { return cars[i].fin ? 100000.f - cars[i].finOrd : cars[i].prog; }   // small base keeps float precision exact
void rankCars() { for (int i = 0; i < NC; i++) ordr[i] = i; sort(ordr, ordr + NC, [](int a, int b) { return key(a) > key(b); }); }

void startRace(int m) {
    setMap(m);
    for (int i = 0; i < NC; i++) {
        Car& c = cars[i]; int slot = NC - 1 - i, j = (N - 3 - 3 * (slot / 2)) % N; float s = (slot % 2) ? 22.f : -22.f;
        c.p = {P[j].x + NR[j].x * s, P[j].y + NR[j].y * s};
        c.a = atan2f(P[(j + 1) % N].y - P[j].y, P[(j + 1) % N].x - P[j].x);
        c.sp = 0; c.str = 0; c.idx = j; c.lap = -1; c.fin = false; c.finOrd = 0; c.finTime = 0; c.lane = 0; c.lapStart = 0; c.prog = -N + j; c.off = 0;
        if (i == 0) { c.maxsp = effSpd(sel); c.acc = effAcc(sel); c.hnd = effHnd(sel); memcpy(c.c, CT[sel].c, 12); }
        else { c.maxsp = (228 + i * 8 + m * 9) * DIFFSPD[diff] + 0.2f * (effSpd(sel) - 280) + rand() % 8; c.acc = 190; c.hnd = 2.5f; c.lane = ((i % 3) - 1) * 26.f; memcpy(c.c, AIC[i - 1], 12); }
    }
    parts.clear(); skids.clear(); bestLap = 0; newRec = false; recBonus = 0; paused = false; finCount = 0; fd = 0; raceTime = 0; cd = 3; mult = MAPMULT[m] * DIFFPAY[diff] / 10; st = COUNT;
    camx = cars[0].p.x; camy = cars[0].p.y; zoom = 1;
}
float angDiff(float d) { while (d > PI) d -= 2 * PI; while (d < -PI) d += 2 * PI; return d; }

void step(Car& c, float dt, float thr, float sr, float brk) {
    float hw = maps[curMap].w * 0.5f;
    float lim = c.maxsp * (c.off > hw + 6 ? 0.45f : 1.f);
    if (thr > 0 && c.sp < lim) c.sp += c.acc * dt;
    if (c.sp > lim) c.sp -= 300 * dt;
    c.sp -= c.sp * 0.35f * dt;
    if (brk > 0) c.sp -= 450 * dt;
    if (thr == 0 && brk == 0) c.sp -= 70 * dt;
    if (c.sp < 0) c.sp = 0;
    c.str += (sr - c.str) * min(1.f, 9 * dt);
    c.a += c.str * c.hnd * dt * max(.25f, min(1.f, c.sp / 120.f)) * (1.2f - 0.5f * c.sp / c.maxsp);
    c.p.x += cosf(c.a) * c.sp * dt; c.p.y += sinf(c.a) * c.sp * dt;
}
void aiDrive(Car& c, float dt) {
    int ti = (c.idx + 7) % N; V t = {P[ti].x + NR[ti].x * c.lane, P[ti].y + NR[ti].y * c.lane}; float d = angDiff(atan2f(t.y - c.p.y, t.x - c.p.x) - c.a);
    step(c, dt, (fabsf(d) > 0.6f && c.sp > 90) ? 0.f : 1.f, max(-1.f, min(1.f, d * 2.5f)), (fabsf(d) > 0.9f && c.sp > 110) ? 1.f : 0.f);
}
void locate(Car& c, float dt) {
    int best = c.idx; float bd = 1e12f;
    for (int k = -12; k <= 12; k++) {
        int j = (c.idx + k + N) % N; float dx = c.p.x - P[j].x, dy = c.p.y - P[j].y, d = dx * dx + dy * dy;
        if (d < bd) { bd = d; best = j; }
    }
    if (c.idx > N * 0.75f && best < N * 0.25f) c.lap++;
    else if (c.idx < N * 0.25f && best > N * 0.75f) c.lap--;
    c.idx = best; c.off = sqrtf(bd); c.prog = (float)c.lap * N + c.idx;
    if (c.off > maps[curMap].w * 0.5f + 110) {   // soft barrier
        c.p.x += (P[best].x - c.p.x) * dt * 2; c.p.y += (P[best].y - c.p.y) * dt * 2; c.sp *= 1 - 1.5f * dt;
    }
}
void endRace() {
    lastRank = cars[0].finOrd;
    lastEarn = lastRank <= 3 ? REWARD[lastRank - 1] * mult / 10 : 0;   // TOP 3 EARN COINS
    recBonus = 0; newRec = false;
    if (bestLap > 0 && (rec[curMap] == 0 || bestLap < rec[curMap])) { rec[curMap] = bestLap; newRec = true; recBonus = 500 * mult / 10; }   // lap-record bonus
    coins += lastEarn + recBonus; save(); rankCars(); st = RESULT;
}
void update(float dt) {
    if (paused) return;
    if (msgT > 0) msgT -= dt;
    for (auto& q : parts) { q.p.x += q.v.x * dt; q.p.y += q.v.y * dt; q.life -= dt * 1.4f; }
    parts.erase(remove_if(parts.begin(), parts.end(), [](const Pt& q) { return q.life <= 0; }), parts.end());
    for (auto& q : skids) q.life -= dt * .2f;
    skids.erase(remove_if(skids.begin(), skids.end(), [](const Pt& q) { return q.life <= 0; }), skids.end());
    if (st == COUNT) { cd -= dt; if (cd <= 0) st = RACE; }
    else if (st == RACE) {
        raceTime += dt;
        for (int i = 0; i < NC; i++) {
            Car& c = cars[i];
            if (i == 0 && !c.fin) {
                float th = (K['w'] || SK[2]) ? 1.f : 0.f, br = (K['s'] || SK[3]) ? 1.f : 0.f;
                float sr = ((K['a'] || SK[0]) ? 1.f : 0.f) - ((K['d'] || SK[1]) ? 1.f : 0.f);
                step(c, dt, th, sr, br);
            } else aiDrive(c, dt);
            int pl = c.lap; locate(c, dt);
            if (i == 0 && c.lap > pl) { if (c.lap >= 1) { float lt = raceTime - c.lapStart; if (bestLap == 0 || lt < bestLap) bestLap = lt; } c.lapStart = raceTime; }
            if (fabsf(c.str) > .55f && c.sp > c.maxsp * .6f && skids.size() < 1600) {       // tyre skid marks
                float ca = cosf(c.a), sa = sinf(c.a);
                for (int w = -1; w <= 1; w += 2) skids.push_back({{c.p.x - ca * 10 - sa * 8 * w, c.p.y - sa * 10 + ca * 8 * w}, {0, 0}, 1.f, false});
            }
            if (!c.fin && c.lap >= LAPS) { c.fin = true; c.finOrd = ++finCount; c.finTime = raceTime; }
            if (c.sp > 50 && parts.size() < 700 && rand() % 2) {
                float ca = cosf(c.a), sa = sinf(c.a);
                parts.push_back({{c.p.x - ca * 20 + rf(-4, 4), c.p.y - sa * 20 + rf(-4, 4)}, {-ca * 30 + rf(-20, 20), -sa * 30 + rf(-20, 20)}, 1.f, c.off > maps[curMap].w / 2});
            }
        }
        for (int i = 0; i < NC; i++) for (int j = i + 1; j < NC; j++) {   // car-to-car bumping
            float dx = cars[j].p.x - cars[i].p.x, dy = cars[j].p.y - cars[i].p.y, d = sqrtf(dx * dx + dy * dy);
            if (d < 28 && d > 0.01f) {
                float o = (28 - d) / 2 / d;
                cars[i].p.x -= dx * o; cars[i].p.y -= dy * o; cars[j].p.x += dx * o; cars[j].p.y += dy * o;
                cars[i].sp *= .99f; cars[j].sp *= .99f;
            }
        }
        if (cars[0].fin) { fd += dt; if (fd > 1.8f) endRace(); }
    }
    if (st == COUNT || st == RACE) {   // smooth camera
        Car& p = cars[0]; float k = min(1.f, 6 * dt);
        camx += (p.p.x + cosf(p.a) * p.sp * 0.25f - camx) * k; camy += (p.p.y + sinf(p.a) * p.sp * 0.25f - camy) * k;
        zoom += (1.05f - 0.25f * p.sp / p.maxsp - zoom) * min(1.f, 2 * dt);
    }
}

// ------------------------------------------------------------ drawing helpers
void rect(float x, float y, float w, float h) { glBegin(GL_QUADS); glVertex2f(x, y); glVertex2f(x + w, y); glVertex2f(x + w, y + h); glVertex2f(x, y + h); glEnd(); }
void circ(float x, float y, float r) {
    glBegin(GL_TRIANGLE_FAN); glVertex2f(x, y);
    for (int i = 0; i <= 28; i++) glVertex2f(x + r * cosf(i * 2 * PI / 28), y + r * sinf(i * 2 * PI / 28));
    glEnd();
}
void text(float x, float y, const char* s, void* f = GLUT_BITMAP_HELVETICA_18) { glRasterPos2f(x, y); for (; *s; s++) glutBitmapCharacter(f, *s); }
void ctext(float cx, float y, const char* s, void* f = GLUT_BITMAP_HELVETICA_18) { text(cx - glutBitmapLength(f, (const unsigned char*)s) / 2.f, y, s, f); }
void bigc(float cx, float y, const char* s, float sc, float lw, float r, float g, float b, float a = 1) {
    float w = 0; for (const char* p = s; *p; p++) w += glutStrokeWidth(GLUT_STROKE_ROMAN, *p);
    glPushMatrix(); glTranslatef(cx - w * sc / 2, y, 0); glScalef(sc, sc, 1); glLineWidth(lw); glColor4f(r, g, b, a);
    for (const char* p = s; *p; p++) glutStrokeCharacter(GLUT_STROKE_ROMAN, *p);
    glPopMatrix();
}
void screen() { glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0, W, 0, H, -1, 1); glMatrixMode(GL_MODELVIEW); glLoadIdentity(); }

void drawCar(float x, float y, float a, float s, const float* c) {
    glPushMatrix(); glTranslatef(x, y, 0); glRotatef(a * 57.2958f, 0, 0, 1); glScalef(s, s, 1);
    if (curMap == 1 && s < 2 && (st == RACE || st == COUNT || st == RESULT)) {   // night headlight beams
        glBlendFunc(GL_SRC_ALPHA, GL_ONE); glBegin(GL_TRIANGLE_FAN); glColor4f(1, 1, .8f, .35f); glVertex2f(16, 0);
        glColor4f(1, 1, .8f, 0); glVertex2f(110, -45); glVertex2f(110, 45); glEnd(); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
    if (curMap == 1 && s < 2) {   // neon underglow
        glBlendFunc(GL_SRC_ALPHA, GL_ONE); glColor4f(c[0], c[1], c[2], .22f); circ(0, 0, 24); glColor4f(c[0], c[1], c[2], .25f); circ(0, 0, 16);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
    glColor4f(0, 0, 0, .16f); circ(0, -2, 20); glColor4f(0, 0, 0, .25f); rect(-20, -11, 45, 20);   // soft shadow
    for (int w = 0; w < 4; w++) {                                                                       // wheels + rims
        float wx = (w & 1) ? 9.f : -14.f, wy = (w & 2) ? 8.f : -12.f;
        glColor3f(.04f, .04f, .05f); rect(wx, wy, 10, 4.5f); glColor3f(.6f, .6f, .66f); rect(wx + 3, wy + 1, 4, 2.5f);
    }
    glColor3f(c[0] * .45f, c[1] * .45f, c[2] * .45f); rect(-25, -10, 6, 20);                         // spoiler
    glColor3f(.08f, .08f, .1f); rect(-24, -1, 6, 2);
    const float bx[8] = {-20, -20, 4, 18, 26, 26, 18, 4}, by[8] = {-7, 7, 9, 6, 2, -2, -6, -9};
    glBegin(GL_POLYGON);                                                                                // shaded body
    for (int i = 0; i < 8; i++) { float k = .85f + .03f * by[i]; glColor3f(min(1.f, c[0] * k), min(1.f, c[1] * k), min(1.f, c[2] * k)); glVertex2f(bx[i], by[i]); }
    glEnd();
    glColor4f(1, 1, 1, .8f); rect(-20, -3, 45, 1.8f); rect(-20, 1.2f, 45, 1.8f);                       // racing stripes
    glBegin(GL_POLYGON);                                                                                // glass cabin
    glColor3f(.04f, .06f, .12f); glVertex2f(-8, -5.5f); glVertex2f(-8, 5.5f);
    glColor3f(.30f, .45f, .65f); glVertex2f(6, 4.5f); glVertex2f(6, -4.5f); glEnd();
    glColor4f(1, 1, 1, .4f); rect(0, 2, 5, 1.5f);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);                                                                  // glowing lights
    glColor4f(1, 1, .8f, .9f); circ(20, 4, 2.2f); circ(20, -4, 2.2f); glColor4f(1, 1, .7f, .22f); circ(20, 4, 6); circ(20, -4, 6);
    glColor4f(1, .1f, .1f, .85f); rect(-21, -8, 2, 4); rect(-21, 4, 2, 4); glColor4f(1, .1f, .1f, .2f); circ(-21, -6, 6); circ(-21, 6, 6);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glPopMatrix();
}
V mp(const Map& m, V p, float cx, float cy, float bw, float bh) {
    float sc = min(bw / (m.x1 - m.x0), bh / (m.y1 - m.y0));
    return {cx + (p.x - (m.x0 + m.x1) / 2) * sc, cy + (p.y - (m.y0 + m.y1) / 2) * sc};
}
void preview(const Map& m, float cx, float cy, float bw, float bh, float lw, const float* c1, const float* c2) {
    for (int pass = 0; pass < 2; pass++) {
        glLineWidth(pass ? lw : lw + 4); glColor3fv(pass ? c2 : c1); glBegin(GL_LINE_LOOP);
        for (auto& p : m.pts) { V q = mp(m, p, cx, cy, bw, bh); glVertex2f(q.x, q.y); }
        glEnd();
    }
}
void coinHUD(float x, float y) {
    glColor3f(1, .8f, .1f); circ(x, y + 6, 11); glColor3f(.85f, .55f, 0); circ(x, y + 6, 7);
    char b[32]; snprintf(b, 32, "%d", coins); glColor3f(1, .9f, .4f); text(x + 20, y, b, GLUT_BITMAP_TIMES_ROMAN_24);
}
void bg() {
    glBegin(GL_QUADS); glColor3f(.02f, .02f, .12f); glVertex2f(0, 0); glVertex2f(W, 0);
    glColor3f(.28f, .06f, .32f); glVertex2f(W, H); glVertex2f(0, H); glEnd();
    for (int i = 0; i < 18; i++) {
        float x = W + 200 - fmodf(T * (300 + i * 37) + i * 173, W + 400); float y = (float)((i * 61) % H);
        if (i & 1) glColor4f(1, .6f, .2f, .25f); else glColor4f(.2f, .9f, 1, .25f);
        rect(x, y, 120 + i * 6, 2.5f);
    }
}
void bar(float x, float y, float w, float f, float r, float g, float b) {
    glColor4f(1, 1, 1, .12f); rect(x, y, w, 14); glColor3f(r, g, b); rect(x, y, w * max(0.f, min(1.f, f)), 14);
}

// ------------------------------------------------------------ world rendering
void drawTrack() {
    Map& M = maps[curMap]; float hw = M.w / 2, k = hw + 9;
    glBegin(GL_QUAD_STRIP); glColor4f(0, 0, 0, .28f);                  // soft drop shadow under the track
    for (int i = 0; i <= N; i++) { int j = i % N; float s = k + 16; glVertex2f(P[j].x + NR[j].x * s, P[j].y + NR[j].y * s); glVertex2f(P[j].x - NR[j].x * s, P[j].y - NR[j].y * s); }
    glEnd();
    glBegin(GL_QUADS);                                           // kerbs
    for (int i = 0; i < N; i++) {
        int j = (i + 1) % N; glColor3fv(((i / 2) & 1) ? M.col[2] : M.col[3]);
        glVertex2f(P[i].x + NR[i].x * k, P[i].y + NR[i].y * k); glVertex2f(P[j].x + NR[j].x * k, P[j].y + NR[j].y * k);
        glVertex2f(P[j].x - NR[j].x * k, P[j].y - NR[j].y * k); glVertex2f(P[i].x - NR[i].x * k, P[i].y - NR[i].y * k);
    }
    glEnd();
    glBegin(GL_QUAD_STRIP); glColor3fv(M.col[1]);                // road
    for (int i = 0; i <= N; i++) { int j = i % N; glVertex2f(P[j].x + NR[j].x * hw, P[j].y + NR[j].y * hw); glVertex2f(P[j].x - NR[j].x * hw, P[j].y - NR[j].y * hw); }
    glEnd();
    glColor4f(1, 1, 1, .5f); glBegin(GL_QUADS);                  // centre dashes
    for (int i = 0; i < N; i++) if (i % 4 < 2) {
        int j = (i + 1) % N;
        glVertex2f(P[i].x + NR[i].x * 2, P[i].y + NR[i].y * 2); glVertex2f(P[j].x + NR[j].x * 2, P[j].y + NR[j].y * 2);
        glVertex2f(P[j].x - NR[j].x * 2, P[j].y - NR[j].y * 2); glVertex2f(P[i].x - NR[i].x * 2, P[i].y - NR[i].y * 2);
    }
    glEnd();
    glBegin(GL_QUAD_STRIP); glColor4f(1, 1, 1, .045f);                 // road sheen (lighter centre band)
    for (int i = 0; i <= N; i++) { int j = i % N; glVertex2f(P[j].x + NR[j].x * hw * .55f, P[j].y + NR[j].y * hw * .55f); glVertex2f(P[j].x - NR[j].x * hw * .55f, P[j].y - NR[j].y * hw * .55f); }
    glEnd();
    glLineWidth(2.5f); glColor4f(1, 1, 1, .7f);                         // solid white edge lines
    for (int s = -1; s <= 1; s += 2) { glBegin(GL_LINE_LOOP); for (int i = 0; i < N; i++) glVertex2f(P[i].x + NR[i].x * (hw - 5) * s, P[i].y + NR[i].y * (hw - 5) * s); glEnd(); }
    V t = {-NR[0].y, NR[0].x}; float cw = M.w / 8;               // checkered start line
    glBegin(GL_QUADS);
    for (int c = 0; c < 8; c++) for (int r = 0; r < 2; r++) {
        if ((c + r) & 1) glColor3f(.05f, .05f, .05f); else glColor3f(1, 1, 1);
        float a0 = -hw + c * cw, a1 = a0 + cw, b0 = r * 8 - 8.f, b1 = b0 + 8;
        glVertex2f(P[0].x + NR[0].x * a0 + t.x * b0, P[0].y + NR[0].y * a0 + t.y * b0); glVertex2f(P[0].x + NR[0].x * a1 + t.x * b0, P[0].y + NR[0].y * a1 + t.y * b0);
        glVertex2f(P[0].x + NR[0].x * a1 + t.x * b1, P[0].y + NR[0].y * a1 + t.y * b1); glVertex2f(P[0].x + NR[0].x * a0 + t.x * b1, P[0].y + NR[0].y * a0 + t.y * b1);
    }
    glEnd();
    if (curMap == 1) {                                           // neon glow
        glBlendFunc(GL_SRC_ALPHA, GL_ONE); glLineWidth(5);
        for (int side = -1; side <= 1; side += 2) {
            glColor4f(side > 0 ? M.col[2][0] : M.col[3][0], side > 0 ? M.col[2][1] : M.col[3][1], side > 0 ? M.col[2][2] : M.col[3][2], .55f);
            glBegin(GL_LINE_LOOP); for (int i = 0; i < N; i++) glVertex2f(P[i].x + NR[i].x * k * side, P[i].y + NR[i].y * k * side); glEnd();
        }
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
}
void world() {
    float hw = W / (2 * zoom), hh = H / (2 * zoom); Map& M = maps[curMap];
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(camx - hw, camx + hw, camy - hh, camy + hh, -1, 1);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    if (curMap == 1) {                                           // neon grid floor
        glLineWidth(1); glColor4f(.5f, .2f, .9f, .12f); glBegin(GL_LINES);
        for (float x = floorf((camx - hw) / 100) * 100; x < camx + hw; x += 100) { glVertex2f(x, camy - hh); glVertex2f(x, camy + hh); }
        for (float y = floorf((camy - hh) / 100) * 100; y < camy + hh; y += 100) { glVertex2f(camx - hw, y); glVertex2f(camx + hw, y); }
        glEnd();
    }
    if (curMap != 1) {                                           // mowed-grass checker pattern
        glColor4f(0, 0, 0, .07f); glBegin(GL_QUADS);
        for (float x = floorf((camx - hw) / 160) * 160; x < camx + hw; x += 160) for (float y = floorf((camy - hh) / 160) * 160; y < camy + hh; y += 160)
            if (((int)floorf(x / 160) + (int)floorf(y / 160)) & 1) { glVertex2f(x, y); glVertex2f(x + 160, y); glVertex2f(x + 160, y + 160); glVertex2f(x, y + 160); }
        glEnd();
    }
    for (auto& d : deco) {
        if (fabsf(d.x - camx) > hw + 40 || fabsf(d.y - camy) > hh + 40) continue;
        if (curMap != 1) {
            glColor4f(0, 0, 0, .25f); circ(d.x + 5, d.y - 5, d.r); glColor3fv(M.col[4]); circ(d.x, d.y, d.r);
            glColor3f(M.col[4][0] + .08f, M.col[4][1] + .15f, M.col[4][2] + .06f); circ(d.x - d.r * .25f, d.y + d.r * .25f, d.r * .6f);
        } else {
            glBlendFunc(GL_SRC_ALPHA, GL_ONE); glColor4f(M.col[4][0], M.col[4][1], M.col[4][2], .22f); circ(d.x, d.y, d.r * 1.8f);
            glColor4f(M.col[4][0], M.col[4][1], M.col[4][2], .9f); circ(d.x, d.y, d.r * .45f); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }
    }
    drawTrack();
    glPointSize(4); glBegin(GL_POINTS); for (auto& q : skids) { glColor4f(0, 0, 0, .3f * q.life); glVertex2f(q.p.x, q.p.y); } glEnd();
    for (auto& q : parts) {
        glPointSize(2 + 7 * (1 - q.life)); if (q.dirt) glColor4f(.45f, .35f, .2f, q.life * .6f); else glColor4f(.85f, .85f, .9f, q.life * .35f);
        glBegin(GL_POINTS); glVertex2f(q.p.x, q.p.y); glEnd();
    }
    for (int i = NC - 1; i >= 0; i--) drawCar(cars[i].p.x, cars[i].p.y, cars[i].a, 1, cars[i].c);
}

// ------------------------------------------------------------ HUD + minimap
void minimap() {
    float s = 200, x0 = W - s - 20, y0 = H - s - 20, cx = x0 + s / 2, cy = y0 + s / 2; Map& M = maps[curMap];
    static const float gA[3] = {.15f, .15f, .2f}, gB[3] = {.85f, .87f, .95f};
    glColor4f(0, 0, 0, .55f); rect(x0, y0, s, s);
    glLineWidth(2); glColor4f(1, 1, 1, .6f); glBegin(GL_LINE_LOOP); glVertex2f(x0, y0); glVertex2f(x0 + s, y0); glVertex2f(x0 + s, y0 + s); glVertex2f(x0, y0 + s); glEnd();
    preview(M, cx, cy, 165, 165, 4, gA, gB);
    for (int i = NC - 1; i >= 0; i--) {
        V q = mp(M, cars[i].p, cx, cy, 165, 165); float r = i == 0 ? 6.5f : 4.5f;
        glColor3f(1, 1, 1); circ(q.x, q.y, r + 1.5f); glColor3fv(cars[i].c); circ(q.x, q.y, r);
    }
    glColor3f(1, 1, 1); text(x0 + 8, y0 + s - 20, "LIVE MAP", GLUT_BITMAP_HELVETICA_12);
}
void hud() {
    screen(); Car& p = cars[0]; char b[64];
    float vg = 170;                                              // cinematic vignette
    glBegin(GL_QUADS);
    glColor4f(0, 0, 0, .5f); glVertex2f(0, 0); glVertex2f(W, 0); glColor4f(0, 0, 0, 0); glVertex2f(W, vg); glVertex2f(0, vg);
    glColor4f(0, 0, 0, .5f); glVertex2f(0, H); glVertex2f(W, H); glColor4f(0, 0, 0, 0); glVertex2f(W, H - vg); glVertex2f(0, H - vg);
    glColor4f(0, 0, 0, .5f); glVertex2f(0, 0); glVertex2f(0, H); glColor4f(0, 0, 0, 0); glVertex2f(vg, H); glVertex2f(vg, 0);
    glColor4f(0, 0, 0, .5f); glVertex2f(W, 0); glVertex2f(W, H); glColor4f(0, 0, 0, 0); glVertex2f(W - vg, H); glVertex2f(W - vg, 0);
    glEnd();
    if (curMap == 1) {                                           // night rain
        glLineWidth(1); glBegin(GL_LINES);
        for (int i = 0; i < 90; i++) {
            float x = W + 100 - fmodf(i * 97.f + T * 140, W + 100.f), y = H - fmodf(i * 53.f + T * (700 + i % 7 * 40), H + 60.f);
            glColor4f(.7f, .8f, 1, 0); glVertex2f(x + 8, y + 24); glColor4f(.7f, .8f, 1, .25f); glVertex2f(x, y);
        }
        glEnd();
    }
    float sf = max(0.f, (p.sp / p.maxsp - .7f) / .3f);          // speed streaks at high speed
    if (sf > 0 && st == RACE) {
        float ca = cosf(p.a), sa = sinf(p.a); glLineWidth(1.5f); glBegin(GL_LINES);
        for (int i = 0; i < 16; i++) {
            unsigned h = (unsigned)(i * 7919 + (int)(T * 30) * 104729); float x = (h % 1000) / 1000.f * W, y = ((h / 1000) % 1000) / 1000.f * H, l = 40 + 70 * sf;
            glColor4f(1, 1, 1, 0); glVertex2f(x - ca * l, y - sa * l); glColor4f(1, 1, 1, .2f * sf); glVertex2f(x, y);
        }
        glEnd();
    }
    glColor4f(0, 0, 0, .45f); rect(15, H - 100, 230, 85);
    snprintf(b, 64, "LAP %d / %d", min(max(p.lap + 1, 1), LAPS), LAPS); glColor3f(1, 1, 1); text(30, H - 45, b, GLUT_BITMAP_TIMES_ROMAN_24);
    rankCars(); int pos = 1; for (int i = 0; i < NC; i++) if (ordr[i] == 0) pos = i + 1;
    snprintf(b, 64, "POS %d / %d", pos, NC); glColor3f(1, .85f, .2f); text(30, H - 78, b, GLUT_BITMAP_TIMES_ROMAN_24);
    coinHUD(30, H - 130);
    float f = min(1.f, p.sp / p.maxsp);
    glColor4f(0, 0, 0, .5f); rect(15, 15, 260, 62);
    glColor3f(.2f, .2f, .25f); rect(30, 25, 230, 12); glColor3f(f, 1 - .6f * f, .2f); rect(30, 25, 230 * f, 12);
    snprintf(b, 64, "%d KM/H", (int)(p.sp * 0.75f)); glColor3f(1, 1, 1); text(30, 48, b, GLUT_BITMAP_TIMES_ROMAN_24);
    snprintf(b, 64, "%d:%05.2f", (int)(raceTime / 60), fmodf(raceTime, 60.f)); glColor3f(1, 1, 1); ctext(W / 2.f, H - 40.f, b, GLUT_BITMAP_TIMES_ROMAN_24);
    if (bestLap > 0) { snprintf(b, 64, "BEST LAP %d:%05.2f", (int)(bestLap / 60), fmodf(bestLap, 60.f)); glColor3f(.6f, 1, .7f); ctext(W / 2.f, H - 68.f, b); }
    minimap();
    if (st == COUNT) { char n[4]; snprintf(n, 4, "%d", (int)ceilf(cd)); bigc(W / 2.f, H / 2.f - 40, n, 1.2f, 8, 1, .8f, .1f); }
    else if (st == RACE && raceTime < 0.8f) bigc(W / 2.f, H / 2.f - 40, "GO!", 1.2f, 8, .2f, 1, .4f);
    if (st == RACE && cars[0].fin) bigc(W / 2.f, H / 2.f + 100, "FINISHED!", .5f, 5, 1, 1, 1);
    if (paused) { glColor4f(0, 0, 0, .55f); rect(0, 0, W, H); bigc(W / 2.f, H / 2.f, "PAUSED", .6f, 6, 1, 1, 1); ctext(W / 2.f, H / 2.f - 50, "[P] Resume     [ESC] Quit to menu"); }
}
void result() {
    screen(); glColor4f(0, 0, 0, .72f); rect(0, 0, W, H);
    if (lastRank <= 3) for (int i = 0; i < 60; i++) {            // podium confetti
        float x = fmodf(i * 137.f, (float)W), y = H - fmodf(T * (90 + i % 5 * 25) + i * 53, (float)H);
        glColor3f(.5f + .5f * sinf((float)i), .5f + .5f * sinf(i * 2.f), .5f + .5f * sinf(i * 3.f)); rect(x, y, 7, 4);
    }
    glColor4f(.08f, .08f, .22f, .95f); rect(W / 2 - 300, 80, 600, 530);
    bigc(W / 2.f, 545, lastRank == 1 ? "VICTORY!" : lastRank <= 3 ? "PODIUM FINISH!" : "RACE RESULT", .35f, 4, lastRank <= 3 ? 1.f : .8f, lastRank <= 3 ? .75f : .8f, lastRank <= 3 ? .2f : .9f);
    glColor3f(.6f, .7f, .9f); text(W / 2 - 150, 498, "DRIVER", GLUT_BITMAP_HELVETICA_12); text(W / 2 - 20, 498, "TIME", GLUT_BITMAP_HELVETICA_12); text(W / 2 + 150, 498, "COINS", GLUT_BITMAP_HELVETICA_12);
    const float med[6][3] = {{1, .8f, .1f}, {.8f, .8f, .88f}, {.8f, .5f, .2f}, {.4f, .4f, .45f}, {.35f, .35f, .4f}, {.3f, .3f, .35f}}; char b[64];
    for (int i = 0; i < NC; i++) {
        float y = 458 - i * 48; int c = ordr[i];
        if (c == 0) { glColor4f(1, 1, 1, .12f); rect(W / 2 - 280, y - 14, 560, 40); }
        glColor3fv(med[i]); circ(W / 2 - 240, y + 6, 16); snprintf(b, 64, "%d", i + 1); glColor3f(0, 0, 0); text(W / 2 - 246, y, b, GLUT_BITMAP_TIMES_ROMAN_24);
        glColor3fv(cars[c].c); rect(W / 2 - 200, y - 2, 30, 16); glColor3f(1, 1, 1); text(W / 2 - 150, y, NAMES[c], GLUT_BITMAP_TIMES_ROMAN_24);
        { char tm[32]; if (cars[c].fin) snprintf(tm, 32, "%d:%05.2f", (int)(cars[c].finTime / 60), fmodf(cars[c].finTime, 60.f)); else snprintf(tm, 32, "RACING"); glColor3f(.8f, .85f, 1); text(W / 2 - 20, y, tm, GLUT_BITMAP_TIMES_ROMAN_24); }
        if (i < 3) { snprintf(b, 64, "+%d", REWARD[i] * mult / 10); glColor3f(1, .85f, .2f); text(W / 2 + 150, y, b, GLUT_BITMAP_TIMES_ROMAN_24); }
        else { glColor3f(.6f, .6f, .65f); text(W / 2 + 150, y, "-", GLUT_BITMAP_TIMES_ROMAN_24); }
    }
    glColor3f(1, 1, 1);
    if (lastEarn > 0) { snprintf(b, 64, "You finished #%d and earned %d coins!", lastRank, lastEarn); glColor3f(.4f, 1, .5f); }
    else { snprintf(b, 64, "You finished #%d - only the top 3 earn coins.", lastRank); glColor3f(1, .5f, .5f); }
    ctext(W / 2.f, 175, b, GLUT_BITMAP_TIMES_ROMAN_24);
    if (newRec) { snprintf(b, 64, "NEW LAP RECORD %d:%05.2f   +%d bonus coins!", (int)(bestLap / 60), fmodf(bestLap, 60.f), recBonus); glColor3f(1, .85f, .2f); ctext(W / 2.f, 148, b); }
    else if (bestLap > 0) { snprintf(b, 64, "Best lap %d:%05.2f", (int)(bestLap / 60), fmodf(bestLap, 60.f)); glColor3f(.8f, .85f, 1); ctext(W / 2.f, 148, b); }
    coinHUD(W / 2.f - 60, 112);
    glColor3f(.8f, .8f, .9f); ctext(W / 2.f, 92, "[ENTER] Menu      [R] Race again");
}

// ------------------------------------------------------------ menus
void menu() {
    screen(); bg();
    bigc(W / 2.f, H - 190, "TURBO RACER", .75f, 14, 1, .4f, 0, .25f);
    bigc(W / 2.f, H - 190, "TURBO RACER", .75f, 5, 1, .85f, .2f);
    glColor3f(1, 1, 1); ctext(W / 2.f, 380, "[1]   RACE", GLUT_BITMAP_TIMES_ROMAN_24);
    ctext(W / 2.f, 330, "[2]   GARAGE", GLUT_BITMAP_TIMES_ROMAN_24); { char db[48]; snprintf(db, 48, "[3]   DIFFICULTY: %s", DIFFN[diff]); ctext(W / 2.f, 280, db, GLUT_BITMAP_TIMES_ROMAN_24); }
    ctext(W / 2.f, 230, "[ESC]  QUIT", GLUT_BITMAP_TIMES_ROMAN_24);
    glColor3f(.7f, .9f, 1); ctext(W / 2.f, 185, "Finish in the TOP 3 to earn coins!");
    glColor3f(.8f, .8f, .9f); ctext(W / 2.f, 155, "W/A/S/D or Arrows: drive    P: pause");
    coinHUD(W - 150.f, H - 40.f);
    drawCar(fmodf(T * 250, W + 300) - 150, 80, 0, 2.6f, CT[sel].c);
}
void mapsel() {
    screen(); bg(); bigc(W / 2.f, H - 100, "SELECT TRACK", .35f, 4, 1, .8f, .2f);
    for (int m = 0; m < NMAP; m++) {
        float x = 40 + m * 350; char b[80]; const Map& M = maps[m];
        glColor4f(1, 1, 1, .08f); rect(x, 130, 330, 430);
        preview(M, x + 165, 360, 270, 230, 6, M.col[2], M.col[1]);
        glColor3f(1, 1, 1); snprintf(b, 80, "[%d]  %s", m + 1, M.name); ctext(x + 165, 500, b, GLUT_BITMAP_TIMES_ROMAN_24);
        glColor3f(.7f, .9f, 1); ctext(x + 165, 205, M.desc, GLUT_BITMAP_HELVETICA_12);
        int mm = MAPMULT[m] * DIFFPAY[diff] / 10; glColor3f(1, .85f, .2f);
        snprintf(b, 80, "Top 3 earn: %d / %d / %d", REWARD[0] * mm / 10, REWARD[1] * mm / 10, REWARD[2] * mm / 10); ctext(x + 165, 175, b);
        if (rec[m] > 0) { snprintf(b, 80, "Lap record: %d:%05.2f", (int)(rec[m] / 60), fmodf(rec[m], 60.f)); glColor3f(.6f, 1, .7f); ctext(x + 165, 148, b, GLUT_BITMAP_HELVETICA_12); }
    }
    char b[80]; snprintf(b, 80, "Difficulty: %s   ([D] to change)", DIFFN[diff]); glColor3f(1, 1, 1); ctext(W / 2.f, 95, b);
    glColor3f(.8f, .8f, .9f); ctext(W / 2.f, 65, "[ESC] Back"); coinHUD(W - 150.f, H - 40.f);
}
void garage() {
    screen(); bg(); bigc(W / 2.f, H - 100, "GARAGE", .4f, 5, 1, .8f, .2f);
    CarType& c = CT[view]; char b[96];
    glColor4f(1, 1, 1, .08f); rect(60, 130, 470, 420);
    drawCar(295, 345, T * .7f, 4.2f, c.c);
    glColor3f(1, 1, 1); ctext(295, 510, c.name, GLUT_BITMAP_TIMES_ROMAN_24);
    text(75, 340, "<", GLUT_BITMAP_TIMES_ROMAN_24); text(505, 340, ">", GLUT_BITMAP_TIMES_ROMAN_24);
    snprintf(b, 96, "%d / 5", view + 1); ctext(295, 150, b);
    float x = 580; int o = owned[view];
    if (sel == view) { glColor3f(.3f, 1, .4f); text(x, 520, "EQUIPPED", GLUT_BITMAP_TIMES_ROMAN_24); }
    else if (o) { glColor3f(.7f, .9f, 1); text(x, 520, "OWNED  -  [ENTER] to equip", GLUT_BITMAP_TIMES_ROMAN_24); }
    else { snprintf(b, 96, "PRICE: %d coins  -  [ENTER] to buy", c.price); glColor3f(1, .85f, .2f); text(x, 520, b, GLUT_BITMAP_TIMES_ROMAN_24); }
    glColor3f(1, 1, 1); text(x, 450, "SPEED"); bar(x + 120, 448, 280, effSpd(view) / 600, 1, .4f, .2f);
    glColor3f(1, 1, 1); text(x, 410, "ACCEL"); bar(x + 120, 408, 280, effAcc(view) / 520, 1, .85f, .2f);
    glColor3f(1, 1, 1); text(x, 370, "HANDLING"); bar(x + 120, 368, 280, effHnd(view) / 3.8f, .3f, .8f, 1);
    const char* un[2] = {"[E] Engine ", "[T] Tires  "};
    for (int t = 0; t < 2; t++) {
        float y = 280 - t * 50; int L = lvl[view][t];
        glColor3f(1, 1, 1);
        if (L >= MAXLVL) snprintf(b, 96, "%s Lv %d/%d   MAX", un[t], L, MAXLVL);
        else snprintf(b, 96, "%s Lv %d/%d   cost %d", un[t], L, MAXLVL, upCost(view, t));
        text(x, y, b, GLUT_BITMAP_TIMES_ROMAN_24);
        for (int k = 0; k < MAXLVL; k++) { glColor3f(k < L ? 1.f : .25f, k < L ? .8f : .25f, k < L ? .1f : .3f); rect(x + k * 28, y - 22, 22, 8); }
    }
    glColor3f(.8f, .8f, .9f); text(x, 150, "A / D : browse     ESC : back");
    if (msgT > 0) { glColor3f(1, .4f, .4f); ctext(W / 2.f, 90, msg, GLUT_BITMAP_TIMES_ROMAN_24); }
    coinHUD(W - 150.f, H - 40.f);
}

void display() {
    bool inRace = st == COUNT || st == RACE || st == RESULT;
    if (inRace) glClearColor(maps[curMap].col[0][0], maps[curMap].col[0][1], maps[curMap].col[0][2], 1); else glClearColor(.02f, .02f, .1f, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    switch (st) {
        case MENU: menu(); break;
        case MAPSEL: mapsel(); break;
        case GARAGE: garage(); break;
        default: world(); hud(); if (st == RESULT) result();
    }
    glutSwapBuffers();
}

// ------------------------------------------------------------ input
void say(const char* s) { snprintf(msg, 80, "%s", s); msgT = 2; }
void upgrade(int t) {
    if (!owned[view]) { say("Buy this car first!"); return; }
    if (lvl[view][t] >= MAXLVL) { say("Already at max level"); return; }
    int c = upCost(view, t); if (coins < c) { say("Not enough coins"); return; }
    coins -= c; lvl[view][t]++; save();
}
void browse(int d) { view = (view + d + 5) % 5; }
void onKey(unsigned char k) {
    switch (st) {
        case MENU: if (k == '3' || k == 'd') diff = (diff + 1) % 3; if (k == '1') st = MAPSEL; if (k == '2') { st = GARAGE; view = sel; } if (k == 27) exit(0); break;
        case MAPSEL: if (k == '1') startRace(0); if (k == '2') startRace(1); if (k == '3') startRace(2); if (k == 'd') diff = (diff + 1) % 3; if (k == 27) st = MENU; break;
        case GARAGE:
            if (k == 27) st = MENU; if (k == 'a') browse(-1); if (k == 'd') browse(1);
            if (k == 'e') upgrade(0); if (k == 't') upgrade(1);
            if (k == 13 || k == 'b') {
                if (owned[view]) { sel = view; save(); }
                else if (coins >= CT[view].price) { coins -= CT[view].price; owned[view] = 1; sel = view; save(); }
                else say("Not enough coins - win races to earn more!");
            }
            break;
        case COUNT: case RACE: if (k == 27) { st = MENU; paused = false; } if (k == 'p') paused = !paused; break;
        case RESULT: if (k == 13) st = MENU; if (k == 'r') startRace(curMap); break;
    }
}
void keyDown(unsigned char k, int, int) { k = tolower(k); K[k] = true; onKey(k); }
void keyUp(unsigned char k, int, int) { K[(unsigned char)tolower(k)] = false; }
void spDown(int k, int, int) {
    if (k == GLUT_KEY_LEFT) { SK[0] = true; if (st == GARAGE) browse(-1); }
    if (k == GLUT_KEY_RIGHT) { SK[1] = true; if (st == GARAGE) browse(1); }
    if (k == GLUT_KEY_UP) SK[2] = true; if (k == GLUT_KEY_DOWN) SK[3] = true;
}
void spUp(int k, int, int) {
    if (k == GLUT_KEY_LEFT) SK[0] = false; if (k == GLUT_KEY_RIGHT) SK[1] = false;
    if (k == GLUT_KEY_UP) SK[2] = false; if (k == GLUT_KEY_DOWN) SK[3] = false;
}
void reshape(int w, int h) { W = w; H = h; glViewport(0, 0, w, h); }
void tick(int) {
    static int last = glutGet(GLUT_ELAPSED_TIME); int now = glutGet(GLUT_ELAPSED_TIME);
    float dt = min(0.05f, (now - last) / 1000.f); last = now; T = now / 1000.f;
    update(dt); glutPostRedisplay(); glutTimerFunc(16, tick, 0);
}

int main(int argc, char** argv) {
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB | GLUT_MULTISAMPLE);
    glutInitWindowSize(W, H); glutCreateWindow("Turbo Racer");
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_LINE_SMOOTH); glEnable(GL_POINT_SMOOTH); glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);
#ifdef GL_MULTISAMPLE
    glEnable(GL_MULTISAMPLE);
#endif
    initMaps(); load(); setMap(0);
    glutIgnoreKeyRepeat(1);
    glutDisplayFunc(display); glutReshapeFunc(reshape);
    glutKeyboardFunc(keyDown); glutKeyboardUpFunc(keyUp); glutSpecialFunc(spDown); glutSpecialUpFunc(spUp);
    glutTimerFunc(16, tick, 0);
    glutMainLoop();
    return 0;
}
