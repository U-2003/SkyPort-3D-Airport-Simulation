// =====================================================================
//  SkyPort 3D  v3.2  -  Large Realistic Airport (OpenGL + Win32)
//
//  YOU CONTROL EVERY FLIGHT (automatic traffic is OFF by default).
//
//  Keys
//    1-4        select aircraft
//    T          selected aircraft: boarding -> taxi -> take off
//    L          selected aircraft (in the air): land
//    E          change landing exit of the selected aircraft (C / D)
//    H          HOLD / release the selected aircraft (stops it on the ground)
//    + / -      increase / decrease speed of selected aircraft
//    0          reset speed of selected aircraft to normal/auto speed
//    A          automatic traffic ON/OFF
//    G          gate camera (close view of the stairs, door and passengers)
//    V          immigration interior camera (view inside terminal)
//    F          follow camera ON/OFF
//    N          day / night        Space  pause
//    Arrow keys rotate camera      W / S  zoom
//    R          weather: clear -> rain -> fog -> rain + fog
//    M          sound ON/OFF       I  HUD ON/OFF
//  Mouse
//    Left click on an aircraft = select it
//    Right button drag = orbit camera        Wheel = zoom
// =====================================================================

#include <windows.h>
#include <GL/gl.h>
#include <GL/glu.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include <mmsystem.h>

#ifndef GET_X_LPARAM
#define GET_X_LPARAM(lp) ((int)(short)LOWORD(lp))
#endif
#ifndef GET_Y_LPARAM
#define GET_Y_LPARAM(lp) ((int)(short)HIWORD(lp))
#endif

#ifdef _MSC_VER
#pragma comment(lib, "opengl32.lib")
#pragma comment(lib, "glu32.lib")
#pragma comment(lib, "winmm.lib")
#endif

const float PI_F = 3.14159265f;
const int   NF   = 4;
const int   PAX  = 6;

// ---------------- airport layout constants ----------------
const float RWY_X       = 26.0f;
const float RWY_Z0      = -60.0f;
const float RWY_Z1      =  60.0f;
const float TWY_X       = 12.0f;
const float HOLD_X      = 18.0f;
const float GATE_X      = -6.5f;
const float DOOR_DX     = -1.3f;
const float DOOR_X      = GATE_X + DOOR_DX;
const float SERVICE_X   = -1.5f;
const float TERM_Z0     = -40.0f;
const float TERM_Z1     =  40.0f;
const float TERM_ZC     =   0.0f;
const float TERM_LEN    =  80.0f;
const float CONN_DEP_Z  = -56.0f;
const float EXIT_Z[2]   = { 38.0f, 52.0f };
const float GATE_Z[NF]  = { -30.0f, -10.0f, 10.0f, 30.0f };

// ---------------- camera ----------------
float camAngleY = 42.0f;
float camAngleX = 22.0f;
float camDist   = 80.0f;
bool  immCam    = false;

// ---------------- flight state machine ----------------
enum FlightState {
    PARKED_AT_GATE,
    BOARDING,
    TAXI_TO_RUNWAY,
    LINEUP,
    TAKEOFF_ROLL,
    CLIMB,
    IN_AIR,
    APPROACH,
    TOUCHDOWN,
    TAXI_TO_GATE,
    DEBOARDING
};

struct Aircraft {
    const char* code;
    FlightState state;
    float x, y, z;
    float yaw, pitch, speed;
    float manualSpeed;
    float gateX, gateZ;
    float stripeR, stripeG, stripeB;
    int   passengersProcessed;
    int   exitIdx;
    float wait;
    float rx[8], rz[8];
    int   rn, wp;
    bool  cleared;
    bool  hold;
};

Aircraft flights[NF];
int selectedFlight = 0;

// ---------------- passengers ----------------
struct GatePassenger {
    bool  active;
    float x, y, z;
    float gz;
    float walkPhase;
    float r, g, b;
    bool  isBoarding;
    int   phase;
};

GatePassenger gatePax[NF][PAX];
float paxTimer[NF];

struct SidewalkPassenger {
    float x, z, speed, walkPhase;
    float r, g, b;
    int dir;
};

SidewalkPassenger sidewalkPeople[5] = {
    {-8.85f, -34.0f, 0.016f, 0.0f, 0.85f, 0.22f, 0.25f,  1},
    {-8.45f, -20.0f, 0.014f, 1.5f, 0.18f, 0.48f, 0.85f, -1},
    {-8.90f,  -3.5f, 0.017f, 3.0f, 0.92f, 0.62f, 0.12f,  1},
    {-8.50f,  12.0f, 0.015f, 4.2f, 0.55f, 0.22f, 0.72f, -1},
    {-8.80f,  28.0f, 0.016f, 2.2f, 0.16f, 0.65f, 0.45f,  1}
};

// ---------------- terminal immigration passengers ----------------
// role: 0 = entering & walking to queue, 1 = waiting in queue, 2 = at immigration desk, 3 = seated waiting, 4 = walking after clearance
enum TermPaxRole {
    TP_ENTER_WALK = 0,
    TP_QUEUE_WAIT = 1,
    TP_AT_DESK    = 2,
    TP_SEATED     = 3,
    TP_EXIT_WALK  = 4
};

struct TermPassenger {
    float x, y, z;
    float targetX, targetZ;
    float yaw;
    float walkPhase;
    float r, g, b;
    int   role;
    int   deskIdx;
    int   seatIdx;
    int   timer;
    bool  sitting;
};

const int N_TERM_PAX = 14;
TermPassenger termPax[N_TERM_PAX];

// ---------------- airside ground vehicles ----------------
struct GroundVeh {
    float z, speed;
    float r, g, b;
    float height;
};

GroundVeh gveh[3] = {
    { -30.0f, 0.035f, 0.95f, 0.75f, 0.12f, 0.35f },
    {   0.0f,-0.030f, 0.92f, 0.93f, 0.96f, 0.55f },
    {  25.0f, 0.028f, 0.95f, 0.45f, 0.10f, 0.35f }
};

// ---------------- road traffic ----------------
struct Car {
    float x, z, speed;
    float r, g, b;
};

Car cars[11];

// ---------------- extra roads ----------------
struct Road { float x, z, sx, sz, shade; bool dashed; };

Road extraRoads[] = {
    { -44.0f,    0.0f,   6.0f, 600.0f, 0.24f, true },
    { -29.0f,   58.0f,  24.0f,   2.8f, 0.26f, true },
    { -29.0f,  -58.0f,  24.0f,   2.8f, 0.26f, true },
    {   5.0f, -100.0f, 100.0f,   3.0f, 0.26f, true },
    {   5.0f,  100.0f, 100.0f,   3.0f, 0.26f, true },
    {  53.5f,    0.0f,   2.2f, 200.0f, 0.28f, true },
    {  43.8f,   70.0f,  19.6f,   2.2f, 0.28f, true },
    {  43.8f,  -70.0f,  19.6f,   2.2f, 0.28f, true },
    {  -2.0f,   94.0f,  60.0f,   2.4f, 0.28f, true }
};
const int NUM_ROADS = sizeof(extraRoads) / sizeof(extraRoads[0]);

// ---------------- animation values ----------------
float shipZ        = -80.0f;
float ship2Z       =  90.0f;
float cloudOffset  = 0.0f;
float radarAngle   = 0.0f;
float arrowBob     = 0.0f;
float seaWavePhase = 0.0f;
int   animTick     = 0;
bool  isNight      = false;
bool  isPaused     = false;
bool  autoMode     = false;
bool  followCam    = false;
HWND  g_hwnd       = NULL;
GLuint listStatic[2] = { 0, 0 };
GLuint g_fontBase = 0;
int    g_winW = 1200, g_winH = 760;
bool   showHUD = true;

// =====================================================================
//  basic drawing helpers
// =====================================================================

GLUquadric* quad() {
    static GLUquadric* q = NULL;
    if (!q) q = gluNewQuadric();
    return q;
}

void setGlow(float r, float g, float b) {
    GLfloat emit[] = { r, g, b, 1.0f };
    glMaterialfv(GL_FRONT, GL_EMISSION, emit);
}
void clearGlow() {
    GLfloat noEmit[] = { 0.0f, 0.0f, 0.0f, 1.0f };
    glMaterialfv(GL_FRONT, GL_EMISSION, noEmit);
}

void drawBox(float sx, float sy, float sz) {
    float x = sx * 0.5f, y = sy * 0.5f, z = sz * 0.5f;
    glBegin(GL_QUADS);
    glNormal3f( 0,  0,  1); glVertex3f(-x,-y, z); glVertex3f( x,-y, z); glVertex3f( x, y, z); glVertex3f(-x, y, z);
    glNormal3f( 0,  0, -1); glVertex3f( x,-y,-z); glVertex3f(-x,-y,-z); glVertex3f(-x, y,-z); glVertex3f( x, y,-z);
    glNormal3f(-1,  0,  0); glVertex3f(-x,-y,-z); glVertex3f(-x,-y, z); glVertex3f(-x, y, z); glVertex3f(-x, y,-z);
    glNormal3f( 1,  0,  0); glVertex3f( x,-y, z); glVertex3f( x,-y,-z); glVertex3f( x, y,-z); glVertex3f( x, y, z);
    glNormal3f( 0,  1,  0); glVertex3f(-x, y, z); glVertex3f( x, y, z); glVertex3f( x, y,-z); glVertex3f(-x, y,-z);
    glNormal3f( 0, -1,  0); glVertex3f(-x,-y,-z); glVertex3f( x,-y,-z); glVertex3f( x,-y, z); glVertex3f(-x,-y, z);
    glEnd();
}

void drawCylinder(float baseR, float topR, float length, int slices = 24) {
    GLUquadric* q = quad();
    gluCylinder(q, baseR, topR, length, slices, 1);
    glPushMatrix(); glRotatef(180.0f, 1.0f, 0.0f, 0.0f); gluDisk(q, 0.0f, baseR, slices, 1); glPopMatrix();
    glPushMatrix(); glTranslatef(0.0f, 0.0f, length); gluDisk(q, 0.0f, topR, slices, 1); glPopMatrix();
}

void drawSphere(float radius, int slices = 16, int stacks = 12) {
    gluSphere(quad(), radius, slices, stacks);
}

void roadColor(float s) {
    float m = isNight ? 0.45f : 1.0f;
    glColor3f(s * m, s * m * 1.02f, s * m * 1.08f);
}

int hash2(int a, int b) {
    return ((a * 73856093) ^ (b * 19349663)) & 0x7fffffff;
}

float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

// =====================================================================
//  procedural textures, weather (rain / fog) and continuous sound
// =====================================================================

GLuint texGrass = 0, texAsphalt = 0;

float texRnd(int i, int j, int period) {
    i = ((i % period) + period) % period;
    j = ((j % period) + period) % period;
    return (hash2(i * 31 + 7, j * 17 + 3) % 1000) / 1000.0f;
}

float texNoise(float x, float y, int period) {
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - xi, fy = y - yi;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    float a = texRnd(xi, yi, period),     b = texRnd(xi + 1, yi, period);
    float c = texRnd(xi, yi + 1, period), d = texRnd(xi + 1, yi + 1, period);
    float top = a + (b - a) * fx, bot = c + (d - c) * fx;
    return top + (bot - top) * fy;
}

GLuint makeTexture(bool grass) {
    const int N = 128;
    static unsigned char img[N * N * 3];
    for (int py = 0; py < N; py++) {
        for (int px = 0; px < N; px++) {
            float coarse = texNoise(px * 8.0f  / N, py * 8.0f  / N, 8);
            float mid    = texNoise(px * 32.0f / N, py * 32.0f / N, 32);
            float speck  = texRnd(px, py, N);
            float r, g, b;
            if (grass) {
                float l = 0.72f + 0.16f * coarse + 0.12f * mid + 0.10f * speck;
                r = l * 0.96f; g = l; b = l * 0.90f;
            } else {
                float l = 0.76f + 0.10f * coarse + 0.07f * mid + 0.09f * speck;
                if (speck > 0.97f) l += 0.15f;
                r = g = b = l;
            }
            int k = (py * N + px) * 3;
            img[k]     = (unsigned char)(clamp01(r) * 255.0f);
            img[k + 1] = (unsigned char)(clamp01(g) * 255.0f);
            img[k + 2] = (unsigned char)(clamp01(b) * 255.0f);
        }
    }
    GLuint id = 0;
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gluBuild2DMipmaps(GL_TEXTURE_2D, 3, N, N, GL_RGB, GL_UNSIGNED_BYTE, img);
    return id;
}

void createTextures() {
    texGrass   = makeTexture(true);
    texAsphalt = makeTexture(false);
}

void drawTexBox(float sx, float sy, float sz, float tile, GLuint tex) {
    float x = sx * 0.5f, y = sy * 0.5f, z = sz * 0.5f;
    float tu = sx / tile, tv = sy / tile, tw = sz / tile;
    if (tex != 0) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    }
    glBegin(GL_QUADS);
    glNormal3f(0, 0, 1);
    glTexCoord2f(0, 0);  glVertex3f(-x, -y, z); glTexCoord2f(tu, 0);  glVertex3f( x, -y, z);
    glTexCoord2f(tu, tv); glVertex3f( x,  y, z); glTexCoord2f(0, tv);  glVertex3f(-x,  y, z);
    glNormal3f(0, 0, -1);
    glTexCoord2f(0, 0);  glVertex3f( x, -y, -z); glTexCoord2f(tu, 0);  glVertex3f(-x, -y, -z);
    glTexCoord2f(tu, tv); glVertex3f(-x,  y, -z); glTexCoord2f(0, tv);  glVertex3f( x,  y, -z);
    glNormal3f(-1, 0, 0);
    glTexCoord2f(0, 0);  glVertex3f(-x, -y, -z); glTexCoord2f(tw, 0);  glVertex3f(-x, -y,  z);
    glTexCoord2f(tw, tv); glVertex3f(-x,  y,  z); glTexCoord2f(0, tv);  glVertex3f(-x,  y, -z);
    glNormal3f(1, 0, 0);
    glTexCoord2f(0, 0);  glVertex3f( x, -y,  z); glTexCoord2f(tw, 0);  glVertex3f( x, -y, -z);
    glTexCoord2f(tw, tv); glVertex3f( x,  y, -z); glTexCoord2f(0, tv);  glVertex3f( x,  y,  z);
    glNormal3f(0, 1, 0);
    glTexCoord2f(0, 0);  glVertex3f(-x,  y,  z); glTexCoord2f(tu, 0);  glVertex3f( x,  y,  z);
    glTexCoord2f(tu, tw); glVertex3f( x,  y, -z); glTexCoord2f(0, tw);  glVertex3f(-x,  y, -z);
    glEnd();
    if (tex != 0) glDisable(GL_TEXTURE_2D);
}

// weather: bit 0 = rain, bit 1 = fog
int weather = 0;
const int NRAIN = 700;
float rainX[NRAIN], rainY[NRAIN], rainZ[NRAIN];
float g_tx = 8.0f, g_ty = 1.5f, g_tz = 0.0f;

const char* getWeatherLabel() {
    switch (weather & 3) {
        case 1: return "RAIN";
        case 2: return "FOG";
        case 3: return "RAIN+FOG";
        default: return "CLEAR";
    }
}

void initRain() {
    for (int i = 0; i < NRAIN; i++) {
        rainX[i] = -70.0f + (hash2(i, 1) % 1400) / 10.0f;
        rainZ[i] = -70.0f + (hash2(i, 2) % 1400) / 10.0f;
        rainY[i] = (hash2(i, 3) % 400) / 10.0f;
    }
}

void updateRain() {
    if (!(weather & 1)) return;
    for (int i = 0; i < NRAIN; i++) {
        rainY[i] -= 0.9f;
        if (rainY[i] < 0.0f) rainY[i] += 40.0f;
    }
}

void drawRain() {
    if (!(weather & 1)) return;
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0.75f, 0.82f, 0.95f, 0.55f);
    glBegin(GL_LINES);
    for (int i = 0; i < NRAIN; i++) {
        float x = g_tx + rainX[i], z = g_tz + rainZ[i];
        glVertex3f(x, rainY[i], z);
        glVertex3f(x + 0.12f, rainY[i] + 1.1f, z);
    }
    glEnd();
    glDisable(GL_BLEND);
    glEnable(GL_LIGHTING);
}

// =====================================================================
//  CONTINUOUS REALISTIC ENGINE & AMBIENT SOUND (Win32 waveOut)
// =====================================================================

const int SND_RATE    = 22050;
const int NUM_BUFS    = 4;
const int BUF_SAMPLES = 2205;

bool      soundOn     = true;
HWAVEOUT  g_waveOut   = NULL;
WAVEHDR   g_waveHdr[NUM_BUFS];
short     g_waveBuf[NUM_BUFS][BUF_SAMPLES];

float g_engPhase1 = 0.0f;
float g_engPhase2 = 0.0f;
float g_engLp1    = 0.0f;
float g_engLp2    = 0.0f;
float g_rainLp    = 0.0f;
float g_curThrust = 0.08f;
int   g_noiseSeed = 1337;

float nextRandNorm() {
    g_noiseSeed = ((g_noiseSeed * 1103515245) + 12345) & 0x7fffffff;
    return ((g_noiseSeed % 2000) / 1000.0f) - 1.0f;
}

float activeSpeed(const Aircraft& ac);

float computeTargetThrust() {
    if (isPaused || !soundOn) return 0.0f;

    float maxThrust = 0.06f;
    for (int i = 0; i < NF; i++) {
        const Aircraft& ac = flights[i];
        float spd = activeSpeed(ac);
        float t = 0.06f;

        switch (ac.state) {
            case PARKED_AT_GATE:
            case BOARDING:
            case DEBOARDING:
                t = 0.07f;
                break;
            case TAXI_TO_RUNWAY:
            case TAXI_TO_GATE:
                t = ac.hold ? 0.08f : (0.18f + clamp01(spd / 0.25f) * 0.20f);
                break;
            case LINEUP:
                t = 0.25f;
                break;
            case TAKEOFF_ROLL:
            case CLIMB:
                t = 0.65f + clamp01(spd / 0.65f) * 0.35f;
                break;
            case IN_AIR:
                t = 0.38f + clamp01(spd / 0.55f) * 0.35f;
                break;
            case APPROACH:
                t = 0.28f + clamp01(spd / 0.45f) * 0.25f;
                break;
            case TOUCHDOWN:
                t = 0.22f + clamp01(spd / 0.45f) * 0.25f;
                break;
        }
        if (i == selectedFlight) t += 0.06f;
        if (t > maxThrust) maxThrust = t;
    }
    return clamp01(maxThrust);
}

void fillAudioBuffer(short* out, int count) {
    float target = computeTargetThrust();

    for (int i = 0; i < count; i++) {
        g_curThrust += (target - g_curThrust) * 0.0018f;

        if (!soundOn || isPaused) {
            out[i] = 0;
            continue;
        }

        float baseFreq = 52.0f + g_curThrust * 95.0f;
        g_engPhase1 += 2.0f * PI_F * baseFreq / SND_RATE;
        g_engPhase2 += 2.0f * PI_F * (baseFreq * 1.97f) / SND_RATE;
        if (g_engPhase1 > 2.0f * PI_F) g_engPhase1 -= 2.0f * PI_F;
        if (g_engPhase2 > 2.0f * PI_F) g_engPhase2 -= 2.0f * PI_F;

        float hum = sinf(g_engPhase1) * (0.14f + 0.16f * g_curThrust)
                  + sinf(g_engPhase2) * (0.05f + 0.08f * g_curThrust);

        float n = nextRandNorm();
        float cutoff = 0.03f + g_curThrust * 0.14f;
        g_engLp1 += cutoff * (n - g_engLp1);
        g_engLp2 += (cutoff * 0.65f) * (g_engLp1 - g_engLp2);
        float jetRumble = g_engLp2 * (0.45f + 1.35f * g_curThrust);

        float rainMix = 0.0f;
        if (weather & 1) {
            g_rainLp += 0.28f * (nextRandNorm() - g_rainLp);
            rainMix = g_rainLp * 0.12f;
        }

        float sample = (hum + jetRumble + rainMix) * 0.55f;
        if (sample >  1.0f) sample =  1.0f;
        if (sample < -1.0f) sample = -1.0f;
        out[i] = (short)(sample * 28000.0f);
    }
}

void initContinuousAudio() {
    WAVEFORMATEX wfx;
    ZeroMemory(&wfx, sizeof(wfx));
    wfx.wFormatTag      = WAVE_FORMAT_PCM;
    wfx.nChannels       = 1;
    wfx.nSamplesPerSec  = SND_RATE;
    wfx.wBitsPerSample  = 16;
    wfx.nBlockAlign     = wfx.nChannels * (wfx.wBitsPerSample / 8);
    wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;

    if (waveOutOpen(&g_waveOut, WAVE_MAPPER, &wfx, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        g_waveOut = NULL;
        return;
    }

    for (int b = 0; b < NUM_BUFS; b++) {
        fillAudioBuffer(g_waveBuf[b], BUF_SAMPLES);
        ZeroMemory(&g_waveHdr[b], sizeof(WAVEHDR));
        g_waveHdr[b].lpData         = (LPSTR)g_waveBuf[b];
        g_waveHdr[b].dwBufferLength = BUF_SAMPLES * sizeof(short);
        waveOutPrepareHeader(g_waveOut, &g_waveHdr[b], sizeof(WAVEHDR));
        waveOutWrite(g_waveOut, &g_waveHdr[b], sizeof(WAVEHDR));
    }
}

void updateContinuousAudio() {
    if (!g_waveOut) return;
    for (int b = 0; b < NUM_BUFS; b++) {
        if (g_waveHdr[b].dwFlags & WHDR_DONE) {
            fillAudioBuffer(g_waveBuf[b], BUF_SAMPLES);
            waveOutWrite(g_waveOut, &g_waveHdr[b], sizeof(WAVEHDR));
        }
    }
}

void shutdownContinuousAudio() {
    if (!g_waveOut) return;
    waveOutReset(g_waveOut);
    for (int b = 0; b < NUM_BUFS; b++) {
        waveOutUnprepareHeader(g_waveOut, &g_waveHdr[b], sizeof(WAVEHDR));
    }
    waveOutClose(g_waveOut);
    g_waveOut = NULL;
}

GLdouble g_mv[16], g_pr[16];
GLint    g_vp[4] = { 0, 0, 1200, 760 };

// =====================================================================
//  model parts (wing, tree, lamp)
// =====================================================================

void drawSweptWing(float span, float rootChord, float tipChord, float sweepBack, float thickness, float side, bool addWinglet = false) {
    float x0 = 0.0f, x1 = side * span;
    float yTop = thickness * 0.5f, yBot = -thickness * 0.5f;
    float zRootFront = rootChord * 0.5f, zRootBack = -rootChord * 0.5f;
    float zTipFront  = zRootFront - sweepBack, zTipBack = zTipFront - tipChord;

    glBegin(GL_QUADS);
    glNormal3f(0.0f, 1.0f, 0.0f);
    glVertex3f(x0, yTop, zRootFront); glVertex3f(x1, yTop, zTipFront);
    glVertex3f(x1, yTop, zTipBack);   glVertex3f(x0, yTop, zRootBack);
    glNormal3f(0.0f, -1.0f, 0.0f);
    glVertex3f(x0, yBot, zRootBack);  glVertex3f(x1, yBot, zTipBack);
    glVertex3f(x1, yBot, zTipFront);  glVertex3f(x0, yBot, zRootFront);
    glNormal3f(0.0f, 0.2f, 1.0f);
    glVertex3f(x0, yBot, zRootFront); glVertex3f(x1, yBot, zTipFront);
    glVertex3f(x1, yTop, zTipFront);  glVertex3f(x0, yTop, zRootFront);
    glNormal3f(0.0f, 0.0f, -1.0f);
    glVertex3f(x0, yTop, zRootBack);  glVertex3f(x1, yTop, zTipBack);
    glVertex3f(x1, yBot, zTipBack);   glVertex3f(x0, yBot, zRootBack);
    glNormal3f(side, 0.0f, 0.0f);
    glVertex3f(x1, yBot, zTipFront);  glVertex3f(x1, yBot, zTipBack);
    glVertex3f(x1, yTop, zTipBack);   glVertex3f(x1, yTop, zTipFront);
    glEnd();

    if (addWinglet) {
        glPushMatrix();
        glTranslatef(x1, 0.0f, (zTipFront + zTipBack) * 0.5f);
        glRotatef(-side * 18.0f, 0.0f, 0.0f, 1.0f);
        glTranslatef(0.0f, 0.26f, -0.05f);
        drawBox(0.04f, 0.52f, tipChord * 0.85f);
        glPopMatrix();
    }
}

void drawRealisticTree(float x, float z, float scale) {
    glPushMatrix();
    glTranslatef(x, 0.0f, z);
    glScalef(scale, scale, scale);

    glColor3f(isNight ? 0.02f : 0.11f, isNight ? 0.07f : 0.28f, isNight ? 0.03f : 0.11f);
    glPushMatrix(); glTranslatef(0.0f, 0.02f, 0.0f); glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);
    gluDisk(quad(), 0.0f, 1.15f, 16, 1);
    glPopMatrix();

    glColor3f(0.36f, 0.22f, 0.11f);
    glPushMatrix(); glRotatef(-90.0f, 1.0f, 0.0f, 0.0f); drawCylinder(0.20f, 0.13f, 1.1f, 12); glPopMatrix();

    float tierY[] = { 0.95f, 1.65f, 2.25f };
    float tierR[] = { 1.15f, 0.88f, 0.58f };
    float tierH[] = { 1.15f, 1.00f, 0.85f };
    float green[] = { 0.28f, 0.36f, 0.44f };

    for (int i = 0; i < 3; i++) {
        glColor3f(isNight ? 0.04f : 0.09f, isNight ? (0.14f + i * 0.03f) : green[i], isNight ? 0.06f : 0.13f);
        glPushMatrix(); glTranslatef(0.0f, tierY[i], 0.0f); glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);
        drawCylinder(tierR[i], 0.02f, tierH[i], 16); glPopMatrix();
    }
    glPopMatrix();
}

void drawStreetLamp(float x, float z) {
    glPushMatrix();
    glTranslatef(x, 0.0f, z);
    glColor3f(0.35f, 0.38f, 0.42f);
    glPushMatrix(); glRotatef(-90.0f, 1.0f, 0.0f, 0.0f); drawCylinder(0.07f, 0.05f, 3.6f, 10); glPopMatrix();
    glPushMatrix(); glTranslatef(0.35f, 3.55f, 0.0f); drawBox(0.8f, 0.06f, 0.06f); glPopMatrix();

    if (isNight) { setGlow(1.0f, 0.88f, 0.55f); glColor3f(1.0f, 0.92f, 0.65f); }
    else         { glColor3f(0.85f, 0.85f, 0.88f); }
    glPushMatrix(); glTranslatef(0.65f, 3.48f, 0.0f); drawSphere(0.16f, 10, 10); glPopMatrix();
    clearGlow();
    glPopMatrix();
}

// =====================================================================
//  STATIC WORLD (compiled into display lists, day and night)
// =====================================================================

void drawGroundBase() {
    glColor3f(isNight ? 0.05f : 0.23f, isNight ? 0.15f : 0.48f, isNight ? 0.08f : 0.20f);
    glPushMatrix(); glTranslatef(-60.0f, -0.05f, 0.0f); drawTexBox(700.0f, 0.08f, 700.0f, 8.0f, texGrass); glPopMatrix();

    glColor3f(isNight ? 0.06f : 0.26f, isNight ? 0.17f : 0.52f, isNight ? 0.09f : 0.22f);
    glPushMatrix(); glTranslatef(17.0f, -0.015f, 0.0f); drawTexBox(78.0f, 0.02f, 180.0f, 6.0f, texGrass); glPopMatrix();
}

void drawHorizonMountains() {
    struct Hill { float x, z, r, hScale; };
    Hill hills[] = {
        {-150.0f,-250.0f, 40.0f, 0.70f}, {-90.0f,-255.0f, 44.0f, 0.75f}, {-30.0f,-250.0f, 42.0f, 0.65f},
        {  30.0f,-255.0f, 42.0f, 0.70f}, { 100.0f,-250.0f, 44.0f, 0.68f},
        {-150.0f, 250.0f, 40.0f, 0.72f}, {-90.0f, 255.0f, 44.0f, 0.68f}, {-30.0f, 250.0f, 40.0f, 0.75f},
        {  30.0f, 255.0f, 42.0f, 0.66f}, { 100.0f, 250.0f, 44.0f, 0.70f},
        {-230.0f,-130.0f, 44.0f, 0.80f}, {-235.0f,   0.0f, 48.0f, 0.85f}, {-230.0f, 130.0f, 44.0f, 0.78f}
    };

    for (int i = 0; i < 13; i++) {
        glColor3f(isNight ? 0.05f : 0.22f, isNight ? 0.12f : 0.42f, isNight ? 0.14f : 0.34f);
        glPushMatrix();
        glTranslatef(hills[i].x, -2.5f, hills[i].z);
        glScalef(1.4f, hills[i].hScale, 1.4f);
        drawSphere(hills[i].r, 18, 12);
        glPopMatrix();
    }
}

void drawSeaStatic() {
    glColor3f(isNight ? 0.22f : 0.82f, isNight ? 0.19f : 0.74f, isNight ? 0.14f : 0.52f);
    glPushMatrix(); glTranslatef(58.0f, 0.0f, 0.0f); drawBox(4.0f, 0.06f, 700.0f); glPopMatrix();

    glColor3f(isNight ? 0.03f : 0.05f, isNight ? 0.14f : 0.42f, isNight ? 0.28f : 0.76f);
    glPushMatrix(); glTranslatef(200.0f, -0.04f, 0.0f); drawBox(280.0f, 0.12f, 700.0f); glPopMatrix();

    glColor3f(0.45f, 0.32f, 0.20f);
    glPushMatrix(); glTranslatef(67.0f, 0.25f, 22.0f); drawBox(14.0f, 0.12f, 1.4f); glPopMatrix();
    for (float px = 61.0f; px <= 73.0f; px += 3.0f) {
        glPushMatrix(); glTranslatef(px, 0.0f, 21.4f); glRotatef(-90.0f, 1.0f, 0.0f, 0.0f); drawCylinder(0.08f, 0.08f, 0.5f, 6); glPopMatrix();
        glPushMatrix(); glTranslatef(px, 0.0f, 22.6f); glRotatef(-90.0f, 1.0f, 0.0f, 0.0f); drawCylinder(0.08f, 0.08f, 0.5f, 6); glPopMatrix();
    }

    float uz[4] = { -14.0f, 0.0f, 14.0f, 28.0f };
    float ur[4] = { 0.90f, 0.15f, 0.95f, 0.95f };
    float ug[4] = { 0.20f, 0.50f, 0.80f, 0.60f };
    float ub[4] = { 0.20f, 0.85f, 0.15f, 0.10f };
    for (int i = 0; i < 4; i++) {
        glPushMatrix();
        glTranslatef(57.8f, 0.03f, uz[i]);
        glColor3f(0.80f, 0.80f, 0.82f);
        glPushMatrix(); glRotatef(-90.0f, 1.0f, 0.0f, 0.0f); drawCylinder(0.03f, 0.03f, 1.7f, 6); glPopMatrix();
        glColor3f(ur[i], ug[i], ub[i]);
        glPushMatrix(); glTranslatef(0.0f, 1.7f, 0.0f); glRotatef(-90.0f, 1.0f, 0.0f, 0.0f); drawCylinder(0.85f, 0.02f, 0.4f, 12); glPopMatrix();
        glPopMatrix();
    }
}

void drawCity() {
    roadColor(0.46f);
    glPushMatrix(); glTranslatef(-95.0f, 0.0f, 0.0f); drawBox(92.0f, 0.04f, 300.0f); glPopMatrix();

    roadColor(0.26f);
    glPushMatrix(); glTranslatef( -74.0f, 0.03f, 0.0f); drawBox(3.2f, 0.03f, 300.0f); glPopMatrix();
    glPushMatrix(); glTranslatef(-108.0f, 0.03f, 0.0f); drawBox(3.2f, 0.03f, 300.0f); glPopMatrix();
    for (int iz = 0; iz < 14; iz++) {
        float sz = -96.0f + iz * 16.0f;
        glPushMatrix(); glTranslatef(-95.0f, 0.03f, sz); drawBox(92.0f, 0.03f, 2.8f); glPopMatrix();
    }
    glColor3f(0.95f, 0.78f, 0.10f);
    for (float z = -148.0f; z < 148.0f; z += 6.0f) {
        glPushMatrix(); glTranslatef( -74.0f, 0.05f, z); drawBox(0.12f, 0.005f, 3.0f); glPopMatrix();
        glPushMatrix(); glTranslatef(-108.0f, 0.05f, z); drawBox(0.12f, 0.005f, 3.0f); glPopMatrix();
    }

    float bx[7] = { -57.0f, -66.5f, -82.0f, -91.0f, -100.0f, -116.0f, -125.0f };
    float pal[6][3] = {
        {0.56f, 0.62f, 0.70f}, {0.65f, 0.68f, 0.72f}, {0.72f, 0.68f, 0.62f},
        {0.48f, 0.56f, 0.65f}, {0.60f, 0.52f, 0.48f}, {0.70f, 0.72f, 0.76f}
    };
    const float w = 6.0f, d = 10.5f;

    for (int ix = 0; ix < 7; ix++) {
        for (int iz = 0; iz < 14; iz++) {
            float bz = -104.0f + iz * 16.0f;
            int hv = hash2(ix + 3, iz + 5);
            float h = 6.0f + (hv % 8) * 2.2f + ix * 2.0f;
            float* c = pal[hv % 6];

            glPushMatrix();
            glTranslatef(bx[ix], h * 0.5f + 0.02f, bz);
            glColor3f(c[0] * (isNight ? 0.45f : 1.0f), c[1] * (isNight ? 0.45f : 1.0f), c[2] * (isNight ? 0.5f : 1.0f));
            drawBox(w, h, d);

            if (hv % 3 == 0) {
                glColor3f(0.35f, 0.38f, 0.42f);
                glPushMatrix(); glTranslatef(0.0f, h * 0.5f + 0.4f, 0.0f); drawBox(w * 0.45f, 0.8f, d * 0.4f); glPopMatrix();
            }

            int k = 0;
            for (float wy = -h * 0.5f + 1.4f; wy < h * 0.5f - 0.8f; wy += 1.9f, k++) {
                bool lit = isNight && ((hv + k) % 3 != 0);
                if (lit) { setGlow(1.0f, 0.86f, 0.42f); glColor3f(1.0f, 0.88f, 0.45f); }
                else     { glColor3f(isNight ? 0.10f : 0.25f, isNight ? 0.12f : 0.45f, isNight ? 0.18f : 0.65f); }
                glPushMatrix(); glTranslatef(w * 0.5f + 0.04f, wy, 0.0f);  drawBox(0.08f, 0.55f, d * 0.75f); glPopMatrix();
                glPushMatrix(); glTranslatef(0.0f, wy, d * 0.5f + 0.04f);  drawBox(w * 0.72f, 0.55f, 0.08f); glPopMatrix();
                if (lit) clearGlow();
            }
            glPopMatrix();
        }
    }

    for (float z = -140.0f; z <= 140.0f; z += 14.0f) {
        drawRealisticTree(-49.0f, z, 1.0f);
        drawRealisticTree(-39.0f, z + 7.0f, 1.0f);
    }
}

void drawExtraRoads() {
    for (int i = 0; i < NUM_ROADS; i++) {
        const Road& r = extraRoads[i];
        roadColor(r.shade);
        glPushMatrix(); glTranslatef(r.x, 0.03f, r.z); drawBox(r.sx, 0.03f, r.sz); glPopMatrix();
        if (r.dashed) {
            glColor3f(0.95f, 0.78f, 0.10f);
            if (r.sz >= r.sx) {
                for (float t = -r.sz * 0.5f + 2.0f; t < r.sz * 0.5f - 2.0f; t += 6.0f) {
                    glPushMatrix(); glTranslatef(r.x, 0.05f, r.z + t); drawBox(0.12f, 0.005f, 3.0f); glPopMatrix();
                }
            } else {
                for (float t = -r.sx * 0.5f + 2.0f; t < r.sx * 0.5f - 2.0f; t += 6.0f) {
                    glPushMatrix(); glTranslatef(r.x + t, 0.05f, r.z); drawBox(3.0f, 0.005f, 0.12f); glPopMatrix();
                }
            }
        }
    }
}

void drawLandside() {
    roadColor(0.42f);
    glPushMatrix(); glTranslatef(-25.5f, 0.0f, 0.0f); drawBox(21.0f, 0.04f, 124.0f); glPopMatrix();

    roadColor(0.26f);
    glPushMatrix(); glTranslatef(-17.0f, 0.03f, 0.0f); drawBox(2.6f, 0.03f, 116.0f); glPopMatrix();
    glColor3f(0.92f, 0.92f, 0.92f);
    for (float z = -56.0f; z < 56.0f; z += 4.0f) {
        glPushMatrix(); glTranslatef(-17.0f, 0.05f, z); drawBox(0.10f, 0.005f, 1.8f); glPopMatrix();
    }

    roadColor(0.30f);
    glPushMatrix(); glTranslatef(-26.75f, 0.03f, 0.0f); drawBox(14.5f, 0.03f, 80.0f); glPopMatrix();

    float pal[6][3] = {
        {0.80f, 0.15f, 0.15f}, {0.15f, 0.35f, 0.80f}, {0.85f, 0.85f, 0.88f},
        {0.12f, 0.12f, 0.14f}, {0.90f, 0.75f, 0.15f}, {0.20f, 0.55f, 0.35f}
    };
    float colX[4] = { -21.5f, -25.0f, -28.5f, -32.0f };
    int n = 0;
    for (int col = 0; col < 4; col++) {
        for (float z = -38.0f; z <= 38.0f; z += 2.1f, n++) {
            if ((n * 7 + col * 3) % 5 == 0) continue;
            float* c = pal[(n + col * 2) % 6];
            float m = isNight ? 0.5f : 1.0f;
            glPushMatrix();
            glTranslatef(colX[col], 0.045f, z);
            glRotatef(90.0f, 0.0f, 1.0f, 0.0f);
            glColor3f(c[0] * m, c[1] * m, c[2] * m);
            glPushMatrix(); glTranslatef(0.0f, 0.2f, 0.0f); drawBox(0.8f, 0.32f, 1.5f); glPopMatrix();
            glColor3f(0.20f * m, 0.25f * m, 0.32f * m);
            glPushMatrix(); glTranslatef(0.0f, 0.45f, -0.05f); drawBox(0.7f, 0.26f, 0.8f); glPopMatrix();
            glPopMatrix();
        }
    }

    for (float z = -56.0f; z <= 56.0f; z += 14.0f) drawStreetLamp(-19.0f, z);
    for (float z = -140.0f; z <= 140.0f; z += 20.0f) drawStreetLamp(-40.2f, z);
}

void drawAirfieldSurface() {
    roadColor(0.38f);
    glPushMatrix(); glTranslatef(-6.0f, 0.008f, TERM_ZC); drawTexBox(6.8f, 0.04f, 76.0f, 4.0f, texAsphalt); glPopMatrix();

    roadColor(0.28f);
    glPushMatrix(); glTranslatef(SERVICE_X, 0.01f, TERM_ZC); drawBox(1.3f, 0.04f, 76.0f); glPopMatrix();
    glColor3f(0.92f, 0.92f, 0.92f);
    for (float z = -37.0f; z < 37.0f; z += 3.0f) {
        glPushMatrix(); glTranslatef(SERVICE_X, 0.032f, z); drawBox(0.06f, 0.005f, 1.2f); glPopMatrix();
    }

    for (int i = 0; i < NF; i++) {
        float gz = GATE_Z[i];
        roadColor(0.33f);
        glPushMatrix(); glTranslatef((-2.6f + (TWY_X - 1.6f)) * 0.5f, 0.012f, gz); drawBox((TWY_X - 1.6f) + 2.6f, 0.04f, 3.6f); glPopMatrix();
        glColor3f(0.95f, 0.78f, 0.10f);
        glPushMatrix(); glTranslatef((GATE_X + TWY_X) * 0.5f, 0.036f, gz); drawBox(TWY_X - GATE_X, 0.01f, 0.14f); glPopMatrix();
        glColor3f(0.90f, 0.90f, 0.90f);
        glPushMatrix(); glTranslatef(-9.0f, 0.036f, gz - 3.9f); drawBox(0.14f, 0.008f, 0.14f); glPopMatrix();
        glPushMatrix(); glTranslatef(-3.0f, 0.036f, gz - 3.9f); drawBox(0.14f, 0.008f, 0.14f); glPopMatrix();
    }

    roadColor(0.33f);
    glPushMatrix(); glTranslatef(TWY_X, 0.008f, 0.0f); drawTexBox(3.2f, 0.04f, 132.0f, 4.0f, texAsphalt); glPopMatrix();
    glColor3f(0.95f, 0.78f, 0.10f);
    glPushMatrix(); glTranslatef(TWY_X, 0.032f, 0.0f); drawBox(0.14f, 0.01f, 131.0f); glPopMatrix();

    float conZ[3] = { CONN_DEP_Z, EXIT_Z[0], EXIT_Z[1] };
    float cx0 = TWY_X + 1.6f, cx1 = RWY_X - 3.4f;
    for (int k = 0; k < 3; k++) {
        roadColor(0.33f);
        glPushMatrix(); glTranslatef((cx0 + cx1) * 0.5f, 0.012f, conZ[k]); drawBox(cx1 - cx0, 0.04f, 3.0f); glPopMatrix();
        glColor3f(0.95f, 0.78f, 0.10f);
        glPushMatrix(); glTranslatef((cx0 + cx1) * 0.5f, 0.036f, conZ[k]); drawBox(cx1 - cx0, 0.01f, 0.14f); glPopMatrix();
        glPushMatrix(); glTranslatef(cx1 - 0.7f, 0.036f, conZ[k]); drawBox(0.08f, 0.01f, 3.0f); glPopMatrix();
        glPushMatrix(); glTranslatef(cx1 - 0.45f, 0.036f, conZ[k]); drawBox(0.08f, 0.01f, 3.0f); glPopMatrix();
    }

    glColor3f(isNight ? 0.12f : 0.17f, isNight ? 0.13f : 0.18f, isNight ? 0.16f : 0.20f);
    glPushMatrix(); glTranslatef(RWY_X, 0.01f, 0.0f); drawTexBox(6.8f, 0.05f, 120.0f, 4.0f, texAsphalt); glPopMatrix();

    glColor3f(0.92f, 0.92f, 0.92f);
    glPushMatrix(); glTranslatef(RWY_X - 3.25f, 0.038f, 0.0f); drawBox(0.15f, 0.01f, 119.0f); glPopMatrix();
    glPushMatrix(); glTranslatef(RWY_X + 3.25f, 0.038f, 0.0f); drawBox(0.15f, 0.01f, 119.0f); glPopMatrix();

    for (float x = -2.4f; x <= 2.4f; x += 0.8f) {
        glPushMatrix(); glTranslatef(RWY_X + x, 0.04f, RWY_Z0 + 3.5f); drawBox(0.4f, 0.01f, 2.5f); glPopMatrix();
        glPushMatrix(); glTranslatef(RWY_X + x, 0.04f, RWY_Z1 - 3.5f); drawBox(0.4f, 0.01f, 2.5f); glPopMatrix();
    }
    for (float z = -48.0f; z <= 48.0f; z += 4.2f) {
        glPushMatrix(); glTranslatef(RWY_X, 0.04f, z); drawBox(0.28f, 0.01f, 2.0f); glPopMatrix();
    }
    for (int s = -1; s <= 1; s += 2) {
        glPushMatrix(); glTranslatef(RWY_X - 1.5f, 0.04f, s * 24.0f); drawBox(0.7f, 0.01f, 3.4f); glPopMatrix();
        glPushMatrix(); glTranslatef(RWY_X + 1.5f, 0.04f, s * 24.0f); drawBox(0.7f, 0.01f, 3.4f); glPopMatrix();
        glPushMatrix(); glTranslatef(RWY_X - 1.1f, 0.04f, s * 36.0f); drawBox(0.4f, 0.01f, 1.8f); glPopMatrix();
        glPushMatrix(); glTranslatef(RWY_X + 1.1f, 0.04f, s * 36.0f); drawBox(0.4f, 0.01f, 1.8f); glPopMatrix();
    }

    glColor3f(0.60f, 0.61f, 0.64f);
    glPushMatrix(); glTranslatef(-8.8f, 0.04f, TERM_ZC); drawBox(1.8f, 0.08f, 80.0f); glPopMatrix();
    glColor3f(0.95f, 0.78f, 0.10f);
    glPushMatrix(); glTranslatef(-7.92f, 0.082f, TERM_ZC); drawBox(0.10f, 0.01f, 80.0f); glPopMatrix();

    for (float z = -36.0f; z <= 36.0f; z += 9.0f) drawStreetLamp(-8.1f, z);

    for (float z = -58.0f; z <= 58.0f; z += 3.8f) {
        if (isNight) setGlow(1.0f, 0.80f, 0.15f);
        glColor3f(isNight ? 1.0f : 0.85f, isNight ? 0.85f : 0.70f, 0.15f);
        glPushMatrix(); glTranslatef(RWY_X - 3.45f, 0.12f, z); drawSphere(0.13f, 8, 8); glPopMatrix();
        glPushMatrix(); glTranslatef(RWY_X + 3.45f, 0.12f, z); drawSphere(0.13f, 8, 8); glPopMatrix();
        clearGlow();
    }

    for (float x = -3.0f; x <= 3.0f; x += 1.0f) {
        setGlow(0.1f, 1.0f, 0.2f); glColor3f(0.1f, 0.9f, 0.2f);
        glPushMatrix(); glTranslatef(RWY_X + x, 0.12f, RWY_Z0 - 0.2f); drawSphere(0.12f, 8, 8); glPopMatrix();
        setGlow(1.0f, 0.1f, 0.1f); glColor3f(0.9f, 0.1f, 0.1f);
        glPushMatrix(); glTranslatef(RWY_X + x, 0.12f, RWY_Z1 + 0.2f); drawSphere(0.12f, 8, 8); glPopMatrix();
        clearGlow();
    }

    if (isNight) {
        setGlow(0.2f, 0.45f, 1.0f); glColor3f(0.2f, 0.4f, 1.0f);
        for (float z = -64.0f; z <= 64.0f; z += 4.0f) {
            glPushMatrix(); glTranslatef(TWY_X - 1.7f, 0.1f, z); drawSphere(0.09f, 6, 6); glPopMatrix();
            glPushMatrix(); glTranslatef(TWY_X + 1.7f, 0.1f, z); drawSphere(0.09f, 6, 6); glPopMatrix();
        }
        clearGlow();
    }
}

void drawAirfieldAidsStatic() {
    for (int k = 0; k < 4; k++) {
        bool red = (k < 2);
        if (isNight) setGlow(red ? 1.0f : 0.95f, red ? 0.1f : 0.95f, red ? 0.1f : 0.95f);
        glColor3f(red ? 0.9f : 0.95f, red ? 0.1f : 0.95f, red ? 0.1f : 0.95f);
        glPushMatrix(); glTranslatef(RWY_X - 5.2f - k * 0.5f, 0.25f, -42.0f); drawBox(0.3f, 0.3f, 0.3f); glPopMatrix();
        clearGlow();
    }

    roadColor(0.28f);
    glPushMatrix(); glTranslatef(34.0f, 0.01f, 0.0f); drawBox(1.6f, 0.04f, 180.0f); glPopMatrix();

    glColor3f(0.70f, 0.72f, 0.75f);
    glPushMatrix(); glTranslatef(17.0f, 0.4f, -90.0f); drawBox(78.0f, 0.8f, 0.15f); glPopMatrix();
    glPushMatrix(); glTranslatef(17.0f, 0.4f,  90.0f); drawBox(78.0f, 0.8f, 0.15f); glPopMatrix();
    glPushMatrix(); glTranslatef(55.5f, 0.4f,   0.0f); drawBox(0.15f, 0.8f, 180.0f); glPopMatrix();

    for (float z = -84.0f; z <= 84.0f; z += 12.0f) {
        if (z > -64.0f && z < -46.0f) continue;
        drawRealisticTree(50.5f, z, 1.0f);
    }
}

// =====================================================================
//  TERMINAL BUILDING + IMMIGRATION HALL (cutaway front so interior is visible)
// =====================================================================

void drawImmigrationInterior() {
    // Terminal tiled interior floor (x: -14.4 .. -9.9, z: -39.5 .. 39.5)
    glColor3f(isNight ? 0.22f : 0.82f, isNight ? 0.24f : 0.84f, isNight ? 0.28f : 0.87f);
    glPushMatrix(); glTranslatef(-12.15f, 0.06f, TERM_ZC); drawBox(4.5f, 0.05f, TERM_LEN - 0.6f); glPopMatrix();

    // Queue carpet lane / guide strips on floor
    glColor3f(0.14f, 0.36f, 0.72f);
    glPushMatrix(); glTranslatef(-10.55f, 0.09f, -12.0f); drawBox(0.55f, 0.015f, 11.0f); glPopMatrix();
    glPushMatrix(); glTranslatef(-10.55f, 0.09f,  12.0f); drawBox(0.55f, 0.015f, 11.0f); glPopMatrix();

    // 4 Immigration Counters / Booths along z = -22, -8, +8, +22
    float deskZ[4] = { -22.0f, -8.0f, 8.0f, 22.0f };
    for (int d = 0; d < 4; d++) {
        float dz = deskZ[d];

        // Counter body
        glColor3f(0.20f, 0.28f, 0.42f);
        glPushMatrix(); glTranslatef(-11.45f, 0.58f, dz); drawBox(0.95f, 1.05f, 2.2f); glPopMatrix();

        // Counter top surface
        glColor3f(0.88f, 0.90f, 0.93f);
        glPushMatrix(); glTranslatef(-11.45f, 1.13f, dz); drawBox(1.05f, 0.08f, 2.3f); glPopMatrix();

        // Glass security screen & overhead IMMIGRATION sign board
        glColor3f(0.55f, 0.78f, 0.92f);
        glPushMatrix(); glTranslatef(-11.35f, 1.52f, dz); drawBox(0.05f, 0.70f, 1.8f); glPopMatrix();

        setGlow(0.10f, 0.55f, 0.95f);
        glColor3f(0.15f, 0.72f, 1.0f);
        glPushMatrix(); glTranslatef(-11.45f, 2.05f, dz); drawBox(0.16f, 0.28f, 1.65f); glPopMatrix();
        clearGlow();

        // Computer monitor on desk
        glColor3f(0.10f, 0.12f, 0.16f);
        glPushMatrix(); glTranslatef(-11.25f, 1.32f, dz - 0.35f); drawBox(0.14f, 0.28f, 0.36f); glPopMatrix();

        // Immigration Officer seated behind counter (at x = -12.15)
        glPushMatrix();
        glTranslatef(-12.15f, 0.08f, dz);
        // Chair
        glColor3f(0.16f, 0.18f, 0.22f);
        glPushMatrix(); glTranslatef(-0.12f, 0.45f, 0.0f); drawBox(0.42f, 0.08f, 0.42f); glPopMatrix();
        glPushMatrix(); glTranslatef(-0.30f, 0.75f, 0.0f); drawBox(0.08f, 0.55f, 0.40f); glPopMatrix();
        // Officer uniform torso & head
        glColor3f(0.10f, 0.22f, 0.46f);
        glPushMatrix(); glTranslatef(0.0f, 0.85f, 0.0f); drawBox(0.26f, 0.42f, 0.34f); glPopMatrix();
        glColor3f(0.92f, 0.74f, 0.60f);
        glPushMatrix(); glTranslatef(0.04f, 1.18f, 0.0f); drawSphere(0.11f, 10, 10); glPopMatrix();
        glColor3f(0.08f, 0.18f, 0.38f);
        glPushMatrix(); glTranslatef(0.04f, 1.26f, 0.0f); drawCylinder(0.13f, 0.14f, 0.08f, 10); glPopMatrix();
        glPopMatrix();

        // Queue stanchion posts in front of counter
        glColor3f(0.75f, 0.78f, 0.82f);
        for (float qz = dz - 1.2f; qz <= dz + 1.2f; qz += 2.4f) {
            glPushMatrix(); glTranslatef(-10.35f, 0.08f, qz); glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);
            drawCylinder(0.03f, 0.03f, 0.75f, 8); glPopMatrix();
        }
    }

    // Waiting Area Chairs / Benches (north & south lounge sections: z = -34 and z = +34)
    float benchZ[2] = { -34.0f, 34.0f };
    for (int b = 0; b < 2; b++) {
        for (int row = 0; row < 2; row++) {
            float bx = -13.3f + row * 1.1f;
            float bz = benchZ[b];
            glColor3f(0.24f, 0.36f, 0.54f);
            glPushMatrix(); glTranslatef(bx, 0.38f, bz); drawBox(0.48f, 0.10f, 3.2f); glPopMatrix();
            glPushMatrix(); glTranslatef(bx - 0.20f, 0.65f, bz); drawBox(0.08f, 0.50f, 3.2f); glPopMatrix();
            glColor3f(0.35f, 0.38f, 0.42f);
            glPushMatrix(); glTranslatef(bx, 0.18f, bz - 1.2f); drawBox(0.42f, 0.32f, 0.08f); glPopMatrix();
            glPushMatrix(); glTranslatef(bx, 0.18f, bz + 1.2f); drawBox(0.42f, 0.32f, 0.08f); glPopMatrix();
        }
    }

    // Interior ceiling lights along hall
    for (float lz = -30.0f; lz <= 30.0f; lz += 15.0f) {
        setGlow(0.95f, 0.92f, 0.75f);
        glColor3f(1.0f, 0.96f, 0.80f);
        glPushMatrix(); glTranslatef(-12.15f, 2.72f, lz); drawBox(1.8f, 0.06f, 0.65f); glPopMatrix();
        clearGlow();
    }
}

void drawBuildingsStatic() {
    // Back wall (west) & end walls (north/south) of Terminal
    glColor3f(0.88f, 0.90f, 0.94f);
    glPushMatrix(); glTranslatef(-14.35f, 1.4f, TERM_ZC); drawBox(0.35f, 2.8f, TERM_LEN); glPopMatrix();
    glPushMatrix(); glTranslatef(-12.15f, 1.4f, TERM_Z0 + 0.2f); drawBox(4.5f, 2.8f, 0.35f); glPopMatrix();
    glPushMatrix(); glTranslatef(-12.15f, 1.4f, TERM_Z1 - 0.2f); drawBox(4.5f, 2.8f, 0.35f); glPopMatrix();

    // Rear roof strip so front view into immigration hall stays open & clear
    glColor3f(0.16f, 0.28f, 0.46f);
    glPushMatrix(); glTranslatef(-13.2f, 2.85f, TERM_ZC); drawBox(2.3f, 0.28f, TERM_LEN + 0.4f); glPopMatrix();

    // Low front sill & pillars (airside side) so immigration hall is clearly visible
    glColor3f(0.86f, 0.88f, 0.92f);
    glPushMatrix(); glTranslatef(-10.0f, 0.22f, TERM_ZC); drawBox(0.25f, 0.44f, TERM_LEN); glPopMatrix();

    glColor3f(0.25f, 0.28f, 0.32f);
    for (float z = -38.0f; z <= 38.0f; z += 8.0f) {
        glPushMatrix(); glTranslatef(-10.0f, 1.45f, z); drawBox(0.14f, 2.75f, 0.16f); glPopMatrix();
    }

    drawImmigrationInterior();

    glColor3f(0.35f, 0.38f, 0.44f);
    glPushMatrix(); glTranslatef(-15.0f, 2.2f, TERM_ZC); drawBox(1.8f, 0.12f, 10.0f); glPopMatrix();
    glPushMatrix(); glTranslatef(-15.8f, 1.1f, TERM_ZC - 4.6f); drawBox(0.12f, 2.2f, 0.12f); glPopMatrix();
    glPushMatrix(); glTranslatef(-15.8f, 1.1f, TERM_ZC + 4.6f); drawBox(0.12f, 2.2f, 0.12f); glPopMatrix();

    glColor3f(0.75f, 0.78f, 0.82f);
    glPushMatrix(); glTranslatef(41.0f, 1.4f, -20.0f); drawBox(5.2f, 2.8f, 7.5f); glPopMatrix();
    glColor3f(0.24f, 0.34f, 0.46f);
    glPushMatrix(); glTranslatef(41.0f, 2.8f, -23.9f); glScalef(2.7f, 0.65f, 1.0f); drawCylinder(1.0f, 1.0f, 7.7f, 20); glPopMatrix();
    if (isNight) setGlow(0.55f, 0.50f, 0.35f);
    glColor3f(isNight ? 0.85f : 0.16f, isNight ? 0.78f : 0.17f, isNight ? 0.55f : 0.20f);
    glPushMatrix(); glTranslatef(38.38f, 1.25f, -20.0f); drawBox(0.1f, 2.3f, 5.5f); glPopMatrix();
    clearGlow();
    roadColor(0.38f);
    glPushMatrix(); glTranslatef(36.6f, 0.01f, -20.0f); drawBox(3.6f, 0.04f, 9.0f); glPopMatrix();

    glColor3f(0.80f, 0.20f, 0.18f);
    glPushMatrix(); glTranslatef(41.0f, 1.0f, 24.0f); drawBox(4.6f, 2.0f, 6.5f); glPopMatrix();
    glColor3f(0.30f, 0.32f, 0.36f);
    glPushMatrix(); glTranslatef(41.0f, 2.1f, 24.0f); drawBox(4.8f, 0.2f, 6.7f); glPopMatrix();
    glColor3f(0.88f, 0.90f, 0.92f);
    glPushMatrix(); glTranslatef(38.68f, 0.9f, 22.6f); drawBox(0.1f, 1.5f, 1.6f); glPopMatrix();
    glPushMatrix(); glTranslatef(38.68f, 0.9f, 25.4f); drawBox(0.1f, 1.5f, 1.6f); glPopMatrix();
    roadColor(0.38f);
    glPushMatrix(); glTranslatef(36.6f, 0.01f, 24.0f); drawBox(3.6f, 0.04f, 9.0f); glPopMatrix();
    glColor3f(0.85f, 0.12f, 0.12f);
    glPushMatrix(); glTranslatef(36.2f, 0.3f, 23.0f); drawBox(0.9f, 0.5f, 2.4f); glPopMatrix();
    glColor3f(0.90f, 0.90f, 0.92f);
    glPushMatrix(); glTranslatef(36.2f, 0.62f, 23.0f); drawBox(0.2f, 0.12f, 2.0f); glPopMatrix();

    float tx[3] = { 44.0f, 44.0f, 48.5f };
    float tz[3] = { -52.0f, -56.5f, -54.0f };
    for (int i = 0; i < 3; i++) {
        glColor3f(0.92f, 0.93f, 0.95f);
        glPushMatrix(); glTranslatef(tx[i], 0.0f, tz[i]); glRotatef(-90.0f, 1.0f, 0.0f, 0.0f); drawCylinder(1.6f, 1.6f, 3.0f, 20); glPopMatrix();
        glColor3f(0.75f, 0.15f, 0.15f);
        glPushMatrix(); glTranslatef(tx[i], 1.6f, tz[i]); glRotatef(-90.0f, 1.0f, 0.0f, 0.0f); drawCylinder(1.62f, 1.62f, 0.25f, 20); glPopMatrix();
    }

    float tx0 = -11.6f, tz0 = 45.5f;
    glColor3f(0.80f, 0.82f, 0.86f);
    glPushMatrix(); glTranslatef(tx0, 1.0f, tz0); drawBox(3.4f, 2.0f, 3.4f); glPopMatrix();
    glColor3f(0.92f, 0.93f, 0.96f);
    glPushMatrix(); glTranslatef(tx0, 2.0f, tz0); glRotatef(-90.0f, 1.0f, 0.0f, 0.0f); drawCylinder(1.05f, 0.75f, 6.2f, 24); glPopMatrix();
    glColor3f(0.22f, 0.26f, 0.32f);
    glPushMatrix(); glTranslatef(tx0, 8.2f, tz0); glRotatef(-90.0f, 1.0f, 0.0f, 0.0f); drawCylinder(1.45f, 1.55f, 0.35f, 24); glPopMatrix();

    if (isNight) setGlow(0.85f, 0.75f, 0.35f);
    glColor3f(isNight ? 0.98f : 0.25f, isNight ? 0.85f : 0.68f, isNight ? 0.40f : 0.92f);
    glPushMatrix(); glTranslatef(tx0, 8.55f, tz0); glRotatef(-90.0f, 1.0f, 0.0f, 0.0f); drawCylinder(1.25f, 1.65f, 1.3f, 24); glPopMatrix();
    clearGlow();

    glColor3f(0.82f, 0.18f, 0.18f);
    glPushMatrix(); glTranslatef(tx0, 9.85f, tz0); glRotatef(-90.0f, 1.0f, 0.0f, 0.0f); drawCylinder(1.75f, 0.4f, 0.45f, 24); glPopMatrix();
}

void drawStaticWorld() {
    drawGroundBase();
    drawHorizonMountains();
    drawSeaStatic();
    drawCity();
    drawExtraRoads();
    drawLandside();
    drawAirfieldSurface();
    drawAirfieldAidsStatic();
    drawBuildingsStatic();
}

void buildStaticLists() {
    bool saved = isNight;
    for (int n = 0; n < 2; n++) {
        isNight = (n == 1);
        if (listStatic[n]) glDeleteLists(listStatic[n], 1);
        listStatic[n] = glGenLists(1);
        glNewList(listStatic[n], GL_COMPILE);
        drawStaticWorld();
        glEndList();
    }
    isNight = saved;
}

// =====================================================================
//  DYNAMIC WORLD : waves, ships, lights, tower radar, clouds
// =====================================================================

void drawShip(float x, float z, float dir, float r, float g, float b) {
    glPushMatrix();
    glTranslatef(x, 0.14f, z);
    if (dir < 0.0f) glRotatef(180.0f, 0.0f, 1.0f, 0.0f);
    glColor3f(0.18f, 0.22f, 0.28f); drawBox(1.8f, 0.7f, 6.5f);
    glColor3f(0.95f, 0.96f, 0.98f); glPushMatrix(); glTranslatef(0.0f, 0.55f, -2.0f); drawBox(1.4f, 0.5f, 2.2f); glPopMatrix();
    glColor3f(0.85f, 0.20f, 0.18f); glPushMatrix(); glTranslatef(0.0f, 0.95f, -2.3f); drawBox(0.5f, 0.45f, 0.6f); glPopMatrix();
    glColor3f(r, g, b);
    for (int k = 0; k < 3; k++) {
        glPushMatrix(); glTranslatef(0.0f, 0.55f, 0.1f + k * 0.9f); drawBox(1.2f, 0.42f, 0.75f); glPopMatrix();
    }
    glPopMatrix();
}

void drawSailboat(float x, float z, float phase) {
    glPushMatrix();
    glTranslatef(x, 0.12f + sinf(phase) * 0.05f, z);
    glRotatef(sinf(phase * 0.7f) * 4.0f, 0.0f, 0.0f, 1.0f);
    glColor3f(0.85f, 0.85f, 0.88f); drawBox(0.7f, 0.25f, 2.2f);
    glColor3f(0.40f, 0.30f, 0.20f);
    glPushMatrix(); glTranslatef(0.0f, 0.1f, 0.0f); glRotatef(-90.0f, 1.0f, 0.0f, 0.0f); drawCylinder(0.03f, 0.03f, 2.6f, 6); glPopMatrix();
    glColor3f(0.98f, 0.98f, 1.0f);
    glBegin(GL_TRIANGLES);
    glNormal3f(0.0f, 0.0f, 1.0f);
    glVertex3f(0.05f, 0.35f, 0.05f); glVertex3f(0.05f, 2.6f, 0.05f); glVertex3f(1.0f, 0.35f, 0.05f);
    glNormal3f(0.0f, 0.0f, -1.0f);
    glVertex3f(0.05f, 0.35f, 0.05f); glVertex3f(1.0f, 0.35f, 0.05f); glVertex3f(0.05f, 2.6f, 0.05f);
    glEnd();
    glPopMatrix();
}

void drawLighthouse(float x, float z) {
    glPushMatrix();
    glTranslatef(x, 0.03f, z);
    glColor3f(0.95f, 0.95f, 0.95f);
    glPushMatrix(); glRotatef(-90.0f, 1.0f, 0.0f, 0.0f); drawCylinder(1.0f, 0.6f, 6.0f, 18); glPopMatrix();
    glColor3f(0.85f, 0.18f, 0.16f);
    for (int k = 0; k < 2; k++) {
        float h0 = 1.0f + k * 2.4f;
        float r0 = 1.0f - 0.4f * (h0 / 6.0f) + 0.02f;
        float r1 = 1.0f - 0.4f * ((h0 + 1.2f) / 6.0f) + 0.02f;
        glPushMatrix(); glTranslatef(0.0f, h0, 0.0f); glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);
        drawCylinder(r0, r1, 1.2f, 18); glPopMatrix();
    }
    glColor3f(0.20f, 0.22f, 0.26f);
    glPushMatrix(); glTranslatef(0.0f, 6.0f, 0.0f); glRotatef(-90.0f, 1.0f, 0.0f, 0.0f); drawCylinder(0.85f, 0.85f, 0.18f, 18); glPopMatrix();
    if (isNight || (animTick / 30) % 2 == 0) { setGlow(1.0f, 0.92f, 0.45f); glColor3f(1.0f, 0.95f, 0.55f); }
    else                                      { glColor3f(0.75f, 0.75f, 0.70f); }
    glPushMatrix(); glTranslatef(0.0f, 6.18f, 0.0f); glRotatef(-90.0f, 1.0f, 0.0f, 0.0f); drawCylinder(0.42f, 0.42f, 0.7f, 14); glPopMatrix();
    clearGlow();
    glColor3f(0.82f, 0.18f, 0.18f);
    glPushMatrix(); glTranslatef(0.0f, 6.88f, 0.0f); glRotatef(-90.0f, 1.0f, 0.0f, 0.0f); drawCylinder(0.62f, 0.02f, 0.7f, 14); glPopMatrix();
    glPopMatrix();
}

void drawSeaDynamic() {
    for (int row = 0; row < 5; row++) {
        float baseX = 63.0f + row * 7.0f;
        for (int seg = -10; seg <= 10; seg++) {
            float wz = seg * 11.0f + sinf(seaWavePhase + row * 1.1f + seg) * 1.3f;
            float wx = baseX + cosf(seaWavePhase * 0.8f + row) * 0.6f;
            glColor3f(isNight ? 0.22f : 0.85f, isNight ? 0.35f : 0.95f, isNight ? 0.50f : 1.0f);
            glPushMatrix(); glTranslatef(wx, 0.03f, wz); drawBox(0.32f, 0.02f, 3.2f); glPopMatrix();
        }
    }
    drawShip(72.0f, shipZ, 1.0f, 0.80f, 0.35f, 0.15f);
    drawShip(92.0f, ship2Z, -1.0f, 0.20f, 0.45f, 0.75f);
    drawSailboat(68.0f, 38.0f, seaWavePhase);
    drawSailboat(80.0f, -42.0f, seaWavePhase + 2.0f);
    drawLighthouse(58.0f, -64.0f);
}

void drawAirfieldAidsDynamic() {
    int flash = (animTick / 4) % 14;
    for (int k = 0; k < 14; k++) {
        float z = RWY_Z0 - 4.0f - k * 3.0f;
        bool on = (flash == 13 - k);
        if (isNight || on) { setGlow(1.0f, 1.0f, 0.95f); glColor3f(1.0f, 1.0f, 0.95f); }
        else               { glColor3f(0.70f, 0.70f, 0.68f); }
        glPushMatrix(); glTranslatef(RWY_X, 0.14f, z); drawSphere(0.16f, 8, 8); glPopMatrix();
        if (k % 3 == 1) {
            for (int s = -2; s <= 2; s++) {
                if (s == 0) continue;
                glPushMatrix(); glTranslatef(RWY_X + s * 0.8f, 0.14f, z); drawSphere(0.13f, 8, 8); glPopMatrix();
            }
        }
        clearGlow();
    }

    glPushMatrix();
    glTranslatef(31.5f, 0.0f, -40.0f);
    glColor3f(0.75f, 0.75f, 0.78f);
    glPushMatrix(); glRotatef(-90.0f, 1.0f, 0.0f, 0.0f); drawCylinder(0.06f, 0.05f, 3.2f, 8); glPopMatrix();
    glTranslatef(0.0f, 3.1f, 0.0f);
    glRotatef(90.0f + sinf(animTick * 0.03f) * 14.0f, 0.0f, 1.0f, 0.0f);
    float rad[4] = { 0.36f, 0.30f, 0.24f, 0.18f };
    for (int s = 0; s < 3; s++) {
        if (s % 2 == 0) glColor3f(0.95f, 0.45f, 0.10f); else glColor3f(0.96f, 0.96f, 0.96f);
        glPushMatrix(); glTranslatef(0.0f, -0.03f * s * s, s * 0.45f); drawCylinder(rad[s], rad[s + 1], 0.45f, 10); glPopMatrix();
    }
    glPopMatrix();
}

void drawTowerTop() {
    float tx0 = -11.6f, tz0 = 45.5f;
    glPushMatrix();
    glTranslatef(tx0, 10.5f, tz0);
    glRotatef(radarAngle, 0.0f, 1.0f, 0.0f);
    glColor3f(0.95f, 0.95f, 0.95f); drawBox(1.6f, 0.35f, 0.12f);
    setGlow(1.0f, 0.1f, 0.1f); glColor3f(1.0f, 0.1f, 0.1f); glTranslatef(0.0f, 0.35f, 0.0f); drawSphere(0.15f, 10, 10);
    clearGlow();
    glPopMatrix();
}

void drawSunMoonStars() {
    glPushMatrix();
    glTranslatef(60.0f, 70.0f, 110.0f);
    if (isNight) { setGlow(0.85f, 0.90f, 1.0f); glColor3f(0.95f, 0.97f, 1.0f); }
    else         { setGlow(0.4f, 0.35f, 0.1f);  glColor3f(1.0f, 0.90f, 0.35f); }
    drawSphere(5.0f, 18, 18);
    clearGlow();
    glPopMatrix();

    if (isNight) {
        setGlow(1.0f, 1.0f, 1.0f); glColor3f(1.0f, 1.0f, 1.0f);
        for (int i = 0; i < 30; i++) {
            int h1 = hash2(i, 11), h2 = hash2(i, 29), h3 = hash2(i, 53);
            float sx = -150.0f + (h1 % 300);
            float sy =   60.0f + (h2 % 50);
            float sz = -150.0f + (h3 % 300);
            glPushMatrix(); glTranslatef(sx, sy, sz); drawSphere(0.35f, 6, 6); glPopMatrix();
        }
        clearGlow();
    }
}

void drawSingleCloud(float x, float y, float z, float scale) {
    glPushMatrix();
    glTranslatef(x, y, z);
    glScalef(scale, scale * 0.65f, scale);
    glColor3f(isNight ? 0.18f : 0.98f, isNight ? 0.22f : 0.98f, isNight ? 0.32f : 1.0f);
    drawSphere(1.6f, 14, 12);
    glPushMatrix(); glTranslatef( 1.4f, -0.2f,  0.2f); drawSphere(1.2f, 12, 10); glPopMatrix();
    glPushMatrix(); glTranslatef(-1.4f, -0.2f, -0.1f); drawSphere(1.3f, 12, 10); glPopMatrix();
    glPushMatrix(); glTranslatef( 0.5f,  0.5f, -0.5f); drawSphere(1.1f, 12, 10); glPopMatrix();
    glPopMatrix();
}

void drawClouds() {
    float baseClouds[][4] = {
        {-40,34,30,2.2f},{12,40,52,2.6f},{44,32,10,2.0f},{-50,36,-30,2.3f},{28,34,-44,1.9f},
        {70,38,-70,2.5f},{-10,42,90,2.3f},{90,36,40,2.0f},{-80,38,-80,2.4f}
    };
    for (int i = 0; i < 9; i++) {
        float cx = baseClouds[i][0] + cloudOffset;
        if (cx > 150.0f) cx -= 300.0f;
        drawSingleCloud(cx, baseClouds[i][1], baseClouds[i][2], baseClouds[i][3]);
    }
}

// =====================================================================
//  people (standing/walking & seated), vehicles, stairs
// =====================================================================

void drawPersonWithLuggage(float x, float y, float z, float yawDeg, float walkPhase,
                            float r, float g, float b, bool sitting = false) {
    glPushMatrix();
    float bobY = sitting ? y : (y + fabs(sin(walkPhase)) * 0.025f);
    glTranslatef(x, bobY, z);
    glRotatef(yawDeg, 0.0f, 1.0f, 0.0f);
    glScalef(0.85f, 0.85f, 0.85f);

    float legSwing = sitting ? 0.0f : (sin(walkPhase) * 30.0f);

    for (int side = -1; side <= 1; side += 2) {
        glPushMatrix();
        glTranslatef(side * 0.075f, 0.42f, 0.0f);
        if (sitting) glRotatef(85.0f, 1.0f, 0.0f, 0.0f);
        else         glRotatef(side * legSwing, 1.0f, 0.0f, 0.0f);
        glColor3f(0.15f, 0.18f, 0.25f);
        glPushMatrix(); glRotatef(90.0f, 1.0f, 0.0f, 0.0f); drawCylinder(0.048f, 0.038f, 0.36f, 10); glPopMatrix();
        glColor3f(0.12f, 0.12f, 0.14f);
        glTranslatef(0.0f, -0.36f, 0.03f);
        drawBox(0.08f, 0.05f, 0.15f);
        glPopMatrix();
    }

    glColor3f(r, g, b);
    glPushMatrix(); glTranslatef(0.0f, 0.42f, 0.0f); glRotatef(-90.0f, 1.0f, 0.0f, 0.0f); glScalef(1.15f, 0.72f, 1.0f);
    drawCylinder(0.11f, 0.13f, 0.36f, 14); glPopMatrix();

    glColor3f(0.22f, 0.24f, 0.28f);
    glPushMatrix(); glTranslatef(0.0f, 0.60f, -0.11f); drawBox(0.20f, 0.24f, 0.10f); glPopMatrix();

    glColor3f(0.92f, 0.74f, 0.60f);
    glPushMatrix(); glTranslatef(0.0f, 0.88f, 0.0f); drawSphere(0.105f, 12, 12); glPopMatrix();
    glColor3f(0.14f, 0.10f, 0.08f);
    glPushMatrix(); glTranslatef(0.0f, 0.91f, -0.02f); drawSphere(0.106f, 12, 10); glPopMatrix();

    glPushMatrix();
    glTranslatef(0.155f, 0.74f, 0.0f); glRotatef(-legSwing * 0.75f, 1.0f, 0.0f, 0.0f);
    glColor3f(r, g, b); glPushMatrix(); glRotatef(90.0f, 1.0f, 0.0f, 0.0f); drawCylinder(0.038f, 0.032f, 0.28f, 10); glPopMatrix();
    glColor3f(0.92f, 0.74f, 0.60f); glTranslatef(0.0f, -0.29f, 0.0f); drawSphere(0.036f, 8, 8);
    glPopMatrix();

    glPushMatrix();
    glTranslatef(-0.155f, 0.74f, 0.0f); glRotatef(-36.0f, 1.0f, 0.0f, 0.0f);
    glColor3f(r, g, b); glPushMatrix(); glRotatef(90.0f, 1.0f, 0.0f, 0.0f); drawCylinder(0.038f, 0.032f, 0.28f, 10); glPopMatrix();
    glColor3f(0.92f, 0.74f, 0.60f); glTranslatef(0.0f, -0.29f, 0.0f); drawSphere(0.036f, 8, 8);
    glPopMatrix();

    if (!sitting) {
        glPushMatrix();
        glTranslatef(-0.17f, 0.19f, -0.28f); glRotatef(22.0f, 1.0f, 0.0f, 0.0f);
        glColor3f(0.18f, 0.35f, 0.55f); drawBox(0.15f, 0.28f, 0.20f);
        glColor3f(0.10f, 0.10f, 0.12f);
        glPushMatrix(); glTranslatef(-0.06f, -0.15f, -0.07f); drawSphere(0.03f, 8, 8); glPopMatrix();
        glPushMatrix(); glTranslatef( 0.06f, -0.15f, -0.07f); drawSphere(0.03f, 8, 8); glPopMatrix();
        glColor3f(0.80f, 0.82f, 0.85f);
        glTranslatef(0.0f, 0.24f, 0.05f); drawBox(0.025f, 0.24f, 0.025f);
        glTranslatef(0.0f, 0.12f, 0.0f); drawBox(0.09f, 0.025f, 0.03f);
        glPopMatrix();
    }

    glPopMatrix();
}

void initTerminalPassengers() {
    float pal[6][3] = {
        {0.85f, 0.22f, 0.25f}, {0.18f, 0.48f, 0.85f}, {0.92f, 0.62f, 0.12f},
        {0.55f, 0.22f, 0.72f}, {0.16f, 0.65f, 0.45f}, {0.88f, 0.35f, 0.55f}
    };
    float deskZ[4] = { -22.0f, -8.0f, 8.0f, 22.0f };
    float seatPositions[6][3] = {
        {-13.3f, 0.44f, -34.8f}, {-13.3f, 0.44f, -33.2f}, {-12.2f, 0.44f, -34.0f},
        {-13.3f, 0.44f,  33.2f}, {-13.3f, 0.44f,  34.8f}, {-12.2f, 0.44f,  34.0f}
    };

    for (int i = 0; i < N_TERM_PAX; i++) {
        TermPassenger& p = termPax[i];
        p.r = pal[i % 6][0]; p.g = pal[i % 6][1]; p.b = pal[i % 6][2];
        p.walkPhase = i * 0.8f;
        p.deskIdx = i % 4;
        p.seatIdx = i % 6;

        if (i < 4) {
            // Waiting in queue / approaching immigration desk
            p.role = TP_QUEUE_WAIT;
            p.sitting = false;
            p.x = -10.55f;
            p.y = 0.09f;
            p.z = deskZ[p.deskIdx] + 1.4f;
            p.targetX = -10.75f;
            p.targetZ = deskZ[p.deskIdx];
            p.yaw = -90.0f;
            p.timer = 90 + i * 45;
        } else if (i < 10) {
            // Seated in waiting lounge
            p.role = TP_SEATED;
            p.sitting = true;
            p.x = seatPositions[p.seatIdx][0];
            p.y = seatPositions[p.seatIdx][1];
            p.z = seatPositions[p.seatIdx][2];
            p.targetX = p.x;
            p.targetZ = p.z;
            p.yaw = 90.0f;
            p.timer = 140 + (i - 4) * 55;
        } else {
            // Entering / walking through immigration hall
            p.role = TP_ENTER_WALK;
            p.sitting = false;
            p.x = -13.8f;
            p.y = 0.09f;
            p.z = -15.0f + (i - 10) * 10.0f;
            p.targetX = -10.55f;
            p.targetZ = deskZ[p.deskIdx] + 1.2f;
            p.yaw = 0.0f;
            p.timer = 0;
        }
    }
}

void updateTerminalPassengers() {
    float deskZ[4] = { -22.0f, -8.0f, 8.0f, 22.0f };
    float seatPositions[6][3] = {
        {-13.3f, 0.44f, -34.8f}, {-13.3f, 0.44f, -33.2f}, {-12.2f, 0.44f, -34.0f},
        {-13.3f, 0.44f,  33.2f}, {-13.3f, 0.44f,  34.8f}, {-12.2f, 0.44f,  34.0f}
    };
    const float spd = 0.022f;

    for (int i = 0; i < N_TERM_PAX; i++) {
        TermPassenger& p = termPax[i];
        p.walkPhase += 0.15f;

        if (p.role == TP_SEATED) {
            p.sitting = true;
            if (p.timer > 0) {
                p.timer--;
            } else {
                // Stand up and walk toward immigration queue
                p.role = TP_ENTER_WALK;
                p.sitting = false;
                p.y = 0.09f;
                p.targetX = -10.55f;
                p.targetZ = deskZ[p.deskIdx] + 1.1f;
            }
            continue;
        }

        if (p.role == TP_QUEUE_WAIT) {
            p.sitting = false;
            p.y = 0.09f;
            float dx = p.targetX - p.x;
            float dz = p.targetZ - p.z;
            float dist = sqrtf(dx * dx + dz * dz);
            if (dist > 0.08f) {
                p.yaw = atan2f(dx, dz) * 180.0f / PI_F;
                p.x += (dx / dist) * spd;
                p.z += (dz / dist) * spd;
            } else {
                p.yaw = -90.0f; // facing immigration desk
                if (p.timer > 0) {
                    p.timer--;
                } else {
                    // Cleared immigration -> walk toward lounge seat
                    p.role = TP_EXIT_WALK;
                    p.targetX = seatPositions[p.seatIdx][0];
                    p.targetZ = seatPositions[p.seatIdx][2];
                }
            }
            continue;
        }

        // Walking (TP_ENTER_WALK or TP_EXIT_WALK)
        p.sitting = false;
        p.y = 0.09f;
        float dx = p.targetX - p.x;
        float dz = p.targetZ - p.z;
        float dist = sqrtf(dx * dx + dz * dz);
        if (dist > 0.10f) {
            p.yaw = atan2f(dx, dz) * 180.0f / PI_F;
            p.x += (dx / dist) * spd;
            p.z += (dz / dist) * spd;
        } else {
            if (p.role == TP_ENTER_WALK) {
                p.role = TP_QUEUE_WAIT;
                p.targetX = -10.75f;
                p.targetZ = deskZ[p.deskIdx];
                p.timer = 110 + (i * 25) % 120;
            } else {
                p.role = TP_SEATED;
                p.sitting = true;
                p.x = seatPositions[p.seatIdx][0];
                p.y = seatPositions[p.seatIdx][1];
                p.z = seatPositions[p.seatIdx][2];
                p.yaw = 90.0f;
                p.timer = 150 + (i * 35) % 140;
            }
        }
    }
}

void drawBoardingStairs(float gateX, float gateZ) {
    glPushMatrix();
    glTranslatef(gateX + DOOR_DX, 0.0f, gateZ);

    glColor3f(0.30f, 0.33f, 0.38f);
    glPushMatrix(); glTranslatef(0.0f, 0.30f, 0.95f); drawBox(0.9f, 0.6f, 0.8f); glPopMatrix();
    glColor3f(0.22f, 0.26f, 0.32f);
    glPushMatrix(); glTranslatef(0.0f, 0.60f, 0.95f); drawBox(1.05f, 0.1f, 0.95f); glPopMatrix();

    glColor3f(0.85f, 0.88f, 0.92f);
    for (int k = 0; k < 5; k++) {
        float h = 0.1f + 0.1f * (k + 1);
        float z = 3.4f - 0.45f * k;
        glPushMatrix(); glTranslatef(0.0f, h * 0.5f, z); drawBox(0.9f, h, 0.42f); glPopMatrix();
    }

    glColor3f(0.15f, 0.45f, 0.85f);
    for (int s = -1; s <= 1; s += 2) {
        glPushMatrix(); glTranslatef(s * 0.47f, 1.17f, 2.175f); glRotatef(10.4f, 1.0f, 0.0f, 0.0f); drawBox(0.04f, 0.05f, 2.55f); glPopMatrix();
        glPushMatrix(); glTranslatef(s * 0.47f, 0.575f, 3.4f);  drawBox(0.04f, 0.75f, 0.04f); glPopMatrix();
        glPushMatrix(); glTranslatef(s * 0.47f, 1.025f, 0.95f); drawBox(0.04f, 0.75f, 0.04f); glPopMatrix();
    }
    glPopMatrix();
}

void drawAllPassengers() {
    for (int i = 0; i < 5; i++) {
        float yaw = (sidewalkPeople[i].dir == 1) ? 0.0f : 180.0f;
        drawPersonWithLuggage(sidewalkPeople[i].x, 0.08f, sidewalkPeople[i].z,
                              yaw, sidewalkPeople[i].walkPhase,
                              sidewalkPeople[i].r, sidewalkPeople[i].g, sidewalkPeople[i].b, false);
    }

    for (int i = 0; i < N_TERM_PAX; i++) {
        const TermPassenger& tp = termPax[i];
        drawPersonWithLuggage(tp.x, tp.y, tp.z, tp.yaw, tp.walkPhase,
                              tp.r, tp.g, tp.b, tp.sitting);
    }

    for (int f = 0; f < NF; f++) {
        for (int i = 0; i < PAX; i++) {
            GatePassenger& p = gatePax[f][i];
            if (!p.active) continue;
            float yaw;
            if (p.isBoarding) yaw = (p.phase == 0) ? 90.0f : 180.0f;
            else              yaw = (p.phase == 1) ? 0.0f : -90.0f;
            drawPersonWithLuggage(p.x, p.y, p.z, yaw, p.walkPhase, p.r, p.g, p.b, false);
        }
    }
}

void drawGroundVehicle(const GroundVeh& v) {
    glPushMatrix();
    glTranslatef(SERVICE_X, 0.05f, v.z);
    if (v.speed < 0.0f) glRotatef(180.0f, 0.0f, 1.0f, 0.0f);

    glColor3f(v.r, v.g, v.b);
    glPushMatrix(); glTranslatef(0.0f, 0.26f, 0.0f); drawBox(0.75f, 0.35f, 1.5f); glPopMatrix();
    glColor3f(0.90f, 0.92f, 0.95f);
    glPushMatrix(); glTranslatef(0.0f, 0.26f + v.height * 0.5f, 0.35f); drawBox(0.70f, v.height * 0.6f, 0.65f); glPopMatrix();

    if ((animTick / 12) % 2 == 0) { setGlow(1.0f, 0.65f, 0.0f); glColor3f(1.0f, 0.7f, 0.1f); }
    else                          { glColor3f(0.6f, 0.4f, 0.05f); }
    glPushMatrix(); glTranslatef(0.0f, 0.26f + v.height * 0.8f, 0.35f); drawSphere(0.07f, 8, 8); glPopMatrix();
    clearGlow();

    if (isNight) setGlow(1.0f, 0.95f, 0.75f);
    glColor3f(1.0f, 0.95f, 0.80f);
    glPushMatrix(); glTranslatef(-0.24f, 0.28f, 0.76f); drawSphere(0.06f, 8, 8); glPopMatrix();
    glPushMatrix(); glTranslatef( 0.24f, 0.28f, 0.76f); drawSphere(0.06f, 8, 8); glPopMatrix();
    clearGlow();

    glColor3f(0.12f, 0.12f, 0.14f);
    float wz[] = {-0.48f, 0.48f};
    for (int i = 0; i < 2; i++) {
        glPushMatrix(); glTranslatef(-0.38f, 0.12f, wz[i]); drawSphere(0.12f, 8, 8); glPopMatrix();
        glPushMatrix(); glTranslatef( 0.38f, 0.12f, wz[i]); drawSphere(0.12f, 8, 8); glPopMatrix();
    }
    glPopMatrix();
}

void drawCar(const Car& c) {
    float m = isNight ? 0.55f : 1.0f;
    glPushMatrix();
    glTranslatef(c.x, 0.05f, c.z);
    if (c.speed < 0.0f) glRotatef(180.0f, 0.0f, 1.0f, 0.0f);
    glColor3f(c.r * m, c.g * m, c.b * m);
    glPushMatrix(); glTranslatef(0.0f, 0.2f, 0.0f); drawBox(0.85f, 0.34f, 1.7f); glPopMatrix();
    glColor3f(0.18f * m, 0.22f * m, 0.30f * m);
    glPushMatrix(); glTranslatef(0.0f, 0.46f, -0.1f); drawBox(0.74f, 0.28f, 0.9f); glPopMatrix();
    glColor3f(0.08f, 0.08f, 0.09f);
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2) {
            glPushMatrix(); glTranslatef(sx * 0.43f, 0.1f, sz * 0.55f); drawBox(0.1f, 0.2f, 0.28f); glPopMatrix();
        }
    if (isNight) setGlow(1.0f, 0.95f, 0.75f);
    glColor3f(1.0f, 0.95f, 0.80f);
    glPushMatrix(); glTranslatef(0.0f, 0.24f, 0.86f); drawBox(0.7f, 0.1f, 0.04f); glPopMatrix();
    clearGlow();
    if (isNight) setGlow(0.9f, 0.1f, 0.1f);
    glColor3f(0.85f, 0.10f, 0.10f);
    glPushMatrix(); glTranslatef(0.0f, 0.24f, -0.86f); drawBox(0.7f, 0.1f, 0.04f); glPopMatrix();
    clearGlow();
    glPopMatrix();
}

// =====================================================================
//  aircraft model
// =====================================================================

void drawAirplaneModel(const Aircraft& ac, bool isSelected) {
    glPushMatrix();
    glTranslatef(ac.x, ac.y, ac.z);

    if (isSelected) {
        glPushMatrix();
        glTranslatef(0.0f, 2.35f + sin(arrowBob) * 0.18f, 0.0f);
        glRotatef(90.0f, 1.0f, 0.0f, 0.0f);
        setGlow(0.1f, 0.85f, 0.25f);
        glColor3f(0.15f, 0.95f, 0.30f);
        drawCylinder(0.28f, 0.01f, 0.45f, 12);
        clearGlow();
        glPopMatrix();
    }
    if (ac.hold) {
        glPushMatrix();
        glTranslatef(0.0f, 3.0f, 0.0f);
        setGlow(1.0f, 0.1f, 0.1f); glColor3f(1.0f, 0.1f, 0.1f);
        drawBox(0.5f, 0.5f, 0.5f);
        clearGlow();
        glPopMatrix();
    }

    glRotatef(ac.yaw,    0.0f, 1.0f, 0.0f);
    glRotatef(-ac.pitch, 1.0f, 0.0f, 0.0f);

    glColor3f(0.98f, 0.98f, 1.0f);
    glPushMatrix(); glTranslatef(0.0f, 0.0f, -2.3f); drawCylinder(0.52f, 0.52f, 4.5f, 28); glPopMatrix();

    glColor3f(ac.stripeR, ac.stripeG, ac.stripeB);
    glPushMatrix(); glTranslatef(0.0f, -0.08f, -2.3f); drawCylinder(0.525f, 0.525f, 4.5f, 28); glPopMatrix();

    glColor3f(0.98f, 0.98f, 1.0f);
    glPushMatrix(); glTranslatef(0.0f, -0.02f, 2.2f); drawCylinder(0.52f, 0.26f, 0.95f, 28); glPopMatrix();
    glColor3f(ac.stripeR, ac.stripeG, ac.stripeB);
    glPushMatrix(); glTranslatef(0.0f, -0.04f, 3.15f); drawCylinder(0.26f, 0.03f, 0.45f, 24); glPopMatrix();

    glColor3f(0.08f, 0.15f, 0.24f);
    glPushMatrix(); glTranslatef(0.0f, 0.24f, 2.45f); glScalef(0.68f, 0.32f, 0.65f); drawSphere(0.55f, 16, 12); glPopMatrix();

    if (isNight) setGlow(1.0f, 0.88f, 0.45f);
    glColor3f(isNight ? 1.0f : 0.15f, isNight ? 0.90f : 0.25f, isNight ? 0.50f : 0.38f);
    for (float wz = -1.8f; wz <= 1.7f; wz += 0.36f) {
        glPushMatrix(); glTranslatef(0.0f, 0.14f, wz); drawBox(1.06f, 0.10f, 0.14f); glPopMatrix();
    }
    clearGlow();

    {
        bool open = (ac.state == BOARDING || ac.state == DEBOARDING);
        if (open) { setGlow(1.0f, 0.82f, 0.45f); glColor3f(1.0f, 0.85f, 0.5f); }
        else      { glColor3f(0.10f, 0.16f, 0.26f); }
        glPushMatrix(); glTranslatef(-0.545f, 0.2f, DOOR_DX); drawBox(0.05f, 0.8f, 0.5f); glPopMatrix();
        clearGlow();
    }

    glColor3f(0.96f, 0.96f, 0.99f);
    glPushMatrix(); glTranslatef(0.0f, 0.08f, -3.6f); drawCylinder(0.14f, 0.52f, 1.3f, 24); glPopMatrix();

    glColor3f(0.82f, 0.85f, 0.89f);
    glPushMatrix();
    glTranslatef(0.0f, -0.08f, 0.3f);
    drawSweptWing(3.6f, 1.45f, 0.45f, 1.15f, 0.10f,  1.0f, true);
    drawSweptWing(3.6f, 1.45f, 0.45f, 1.15f, 0.10f, -1.0f, true);
    glPopMatrix();

    setGlow(1.0f, 0.15f, 0.15f);
    glColor3f(1.0f, 0.15f, 0.15f); glPushMatrix(); glTranslatef( 3.6f, -0.06f, -0.85f); drawSphere(0.09f, 8, 8); glPopMatrix();
    setGlow(0.15f, 1.0f, 0.25f);
    glColor3f(0.15f, 1.0f, 0.25f); glPushMatrix(); glTranslatef(-3.6f, -0.06f, -0.85f); drawSphere(0.09f, 8, 8); glPopMatrix();
    clearGlow();

    float engineX[] = {-1.55f, 1.55f};
    for (int i = 0; i < 2; i++) {
        glPushMatrix();
        glTranslatef(engineX[i], -0.34f, 0.05f);
        glColor3f(0.65f, 0.68f, 0.72f); glPushMatrix(); glTranslatef(0.0f, 0.22f, 0.45f); drawBox(0.10f, 0.22f, 0.65f); glPopMatrix();
        glColor3f(0.88f, 0.90f, 0.92f); drawCylinder(0.24f, 0.22f, 1.05f, 20);
        glColor3f(0.12f, 0.13f, 0.15f); glTranslatef(0.0f, 0.0f, 1.02f); drawCylinder(0.21f, 0.21f, 0.08f, 20);
        glColor3f(0.95f, 0.95f, 0.98f); glTranslatef(0.0f, 0.0f, 0.05f); drawCylinder(0.07f, 0.01f, 0.12f, 12);
        glPopMatrix();
    }

    glColor3f(0.82f, 0.85f, 0.89f);
    glPushMatrix();
    glTranslatef(0.0f, 0.16f, -3.1f);
    drawSweptWing(1.35f, 0.70f, 0.25f, 0.45f, 0.07f,  1.0f, false);
    drawSweptWing(1.35f, 0.70f, 0.25f, 0.45f, 0.07f, -1.0f, false);
    glPopMatrix();

    glColor3f(ac.stripeR, ac.stripeG, ac.stripeB);
    glBegin(GL_QUADS);
    glNormal3f(-1, 0, 0);
    glVertex3f(-0.05f, 0.18f, -2.4f); glVertex3f(-0.05f, 0.18f, -3.5f);
    glVertex3f(-0.03f, 1.58f, -3.8f); glVertex3f(-0.03f, 1.58f, -3.2f);
    glNormal3f(1, 0, 0);
    glVertex3f(0.05f, 0.18f, -3.5f);  glVertex3f(0.05f, 0.18f, -2.4f);
    glVertex3f(0.03f, 1.58f, -3.2f);  glVertex3f(0.03f, 1.58f, -3.8f);
    glNormal3f(0, 1, 0);
    glVertex3f(-0.03f, 1.58f, -3.2f); glVertex3f(-0.03f, 1.58f, -3.8f);
    glVertex3f( 0.03f, 1.58f, -3.8f); glVertex3f( 0.03f, 1.58f, -3.2f);
    glEnd();

    if (ac.state != PARKED_AT_GATE && (animTick / 10) % 2 == 0) {
        setGlow(1.0f, 1.0f, 1.0f); glColor3f(1.0f, 1.0f, 1.0f);
        glPushMatrix(); glTranslatef(0.0f, 1.62f, -3.6f); drawSphere(0.07f, 6, 6); glPopMatrix();
        clearGlow();
    }

    if (ac.y < 2.5f) {
        glColor3f(0.65f, 0.68f, 0.72f);
        glPushMatrix(); glTranslatef( 0.0f, -0.55f,  2.1f); drawBox(0.06f, 0.25f, 0.06f); glPopMatrix();
        glPushMatrix(); glTranslatef(-0.75f, -0.55f, -0.2f); drawBox(0.07f, 0.25f, 0.07f); glPopMatrix();
        glPushMatrix(); glTranslatef( 0.75f, -0.55f, -0.2f); drawBox(0.07f, 0.25f, 0.07f); glPopMatrix();

        glColor3f(0.14f, 0.14f, 0.16f);
        glPushMatrix(); glTranslatef( 0.0f, -0.68f,  2.1f); drawSphere(0.15f, 10, 10); glPopMatrix();
        glPushMatrix(); glTranslatef(-0.75f, -0.68f, -0.2f); drawSphere(0.18f, 10, 10); glPopMatrix();
        glPushMatrix(); glTranslatef( 0.75f, -0.68f, -0.2f); drawSphere(0.18f, 10, 10); glPopMatrix();
    }
    glPopMatrix();
}

// =====================================================================
//  flight logic : taxi routes, runway control & manual speed control
// =====================================================================

const char* getShortState(FlightState st) {
    switch (st) {
        case PARKED_AT_GATE: return "GATE";
        case BOARDING:       return "BOARDING";
        case TAXI_TO_RUNWAY: return "TAXI-OUT";
        case LINEUP:         return "LINE-UP";
        case TAKEOFF_ROLL:   return "TAKEOFF";
        case CLIMB:          return "CLIMB";
        case IN_AIR:         return "IN-AIR";
        case APPROACH:       return "APPROACH";
        case TOUCHDOWN:      return "LANDING";
        case TAXI_TO_GATE:   return "TAXI-IN";
        case DEBOARDING:     return "DEBOARD";
    }
    return "";
}

float angleDiff(float a, float b) {
    return fmodf(a - b + 540.0f, 360.0f) - 180.0f;
}

void normalizeYaw(Aircraft& ac) {
    while (ac.yaw >  180.0f) ac.yaw -= 360.0f;
    while (ac.yaw < -180.0f) ac.yaw += 360.0f;
}

bool onRunway(const Aircraft& a) {
    return fabsf(a.x - RWY_X) < 4.5f;
}

float taxiSpeed(const Aircraft& ac) {
    return onRunway(ac) ? 0.16f : 0.09f;
}

float activeSpeed(const Aircraft& ac) {
    if (ac.hold) return 0.0f;
    if (ac.state == PARKED_AT_GATE || ac.state == BOARDING || ac.state == DEBOARDING) return 0.0f;
    if (ac.manualSpeed >= 0.0f) return ac.manualSpeed;
    if (ac.state == TAXI_TO_RUNWAY || ac.state == TAXI_TO_GATE) return taxiSpeed(ac);
    return ac.speed;
}

void adjustSelectedSpeed(float delta) {
    Aircraft& ac = flights[selectedFlight];
    if (ac.state == PARKED_AT_GATE || ac.state == BOARDING || ac.state == DEBOARDING) return;

    float base = (ac.manualSpeed >= 0.0f) ? ac.manualSpeed : activeSpeed(ac);
    base += delta;
    if (base < 0.02f) base = 0.02f;
    if (base > 1.20f) base = 1.20f;
    ac.manualSpeed = base;
    ac.speed = base;
}

void resetSelectedSpeed() {
    Aircraft& ac = flights[selectedFlight];
    ac.manualSpeed = -1.0f;
    if (ac.state == TAXI_TO_RUNWAY || ac.state == TAXI_TO_GATE) ac.speed = taxiSpeed(ac);
    else if (ac.state == TAKEOFF_ROLL || ac.state == CLIMB) ac.speed = 0.55f;
    else if (ac.state == APPROACH || ac.state == TOUCHDOWN) ac.speed = 0.22f;
}

bool isRunwayClear(int me) {
    for (int j = 0; j < NF; j++) {
        if (j == me) continue;
        const Aircraft& o = flights[j];
        switch (o.state) {
            case LINEUP:
            case TAKEOFF_ROLL:
            case APPROACH:
            case TOUCHDOWN:      return false;
            case CLIMB:          if (o.z < RWY_Z1 + 2.0f) return false; break;
            case TAXI_TO_RUNWAY: if (o.cleared) return false; break;
            case TAXI_TO_GATE:   if (onRunway(o)) return false; break;
            default: break;
        }
    }
    return true;
}

bool isBlockedAhead(int me) {
    const Aircraft& a = flights[me];
    float fx = sinf(a.yaw * PI_F / 180.0f);
    float fz = cosf(a.yaw * PI_F / 180.0f);
    for (int j = 0; j < NF; j++) {
        if (j == me) continue;
        const Aircraft& o = flights[j];
        if (o.state != TAXI_TO_RUNWAY && o.state != TAXI_TO_GATE &&
            o.state != LINEUP && o.state != TOUCHDOWN) continue;
        float dx = o.x - a.x, dz = o.z - a.z;
        float d = sqrtf(dx * dx + dz * dz);
        if (d < 0.01f || d > 7.0f) continue;
        if ((dx * fx + dz * fz) / d > 0.5f) return true;
    }
    return false;
}

bool followRoute(Aircraft& ac, float spd) {
    if (ac.wp >= ac.rn) return true;
    float dx = ac.rx[ac.wp] - ac.x;
    float dz = ac.rz[ac.wp] - ac.z;
    float dist = sqrtf(dx * dx + dz * dz);
    if (dist < 0.15f) {
        ac.x = ac.rx[ac.wp];
        ac.z = ac.rz[ac.wp];
        ac.wp++;
        return ac.wp >= ac.rn;
    }
    float want = atan2f(dx, dz) * 180.0f / PI_F;
    float d = angleDiff(want, ac.yaw);
    const float turn = 3.5f;
    if (fabsf(d) > turn) ac.yaw += (d > 0.0f) ? turn : -turn;
    else                 ac.yaw = want;
    normalizeYaw(ac);

    if (fabsf(angleDiff(want, ac.yaw)) < 20.0f) {
        float step = (spd < dist) ? spd : dist;
        ac.x += sinf(ac.yaw * PI_F / 180.0f) * step;
        ac.z += cosf(ac.yaw * PI_F / 180.0f) * step;
    }
    return false;
}

void buildTaxiOutRoute(int i) {
    Aircraft& a = flights[i];
    a.rn = 4; a.wp = 0; a.cleared = false;
    a.rx[0] = TWY_X;  a.rz[0] = a.gateZ;
    a.rx[1] = TWY_X;  a.rz[1] = CONN_DEP_Z;
    a.rx[2] = HOLD_X; a.rz[2] = CONN_DEP_Z;
    a.rx[3] = RWY_X;  a.rz[3] = CONN_DEP_Z;
}

void buildTaxiInRoute(int i) {
    Aircraft& a = flights[i];
    float ez = EXIT_Z[a.exitIdx];
    a.rn = 4; a.wp = 0;
    a.rx[0] = RWY_X;   a.rz[0] = ez;
    a.rx[1] = TWY_X;   a.rz[1] = ez;
    a.rx[2] = TWY_X;   a.rz[2] = a.gateZ;
    a.rx[3] = a.gateX; a.rz[3] = a.gateZ;
}

void startBoarding(int i) {
    Aircraft& a = flights[i];
    a.passengersProcessed = 0;
    a.manualSpeed = -1.0f;
    paxTimer[i] = 0.5f;
    for (int k = 0; k < PAX; k++) gatePax[i][k].active = false;
    a.state = BOARDING;
}

void startLanding(int i) {
    Aircraft& a = flights[i];
    a.x = RWY_X;
    a.y = 16.0f;
    a.z = -112.0f;
    a.yaw = 0.0f;
    a.pitch = -7.0f;
    a.manualSpeed = -1.0f;
    a.speed = 0.22f;
    a.state = APPROACH;
}

float stairHeight(float dz) {
    if (dz >= 3.62f) return 0.08f;
    if (dz >= 1.39f) {
        int k = (int)((3.62f - dz) / 0.45f);
        if (k > 4) k = 4;
        return 0.1f + 0.1f * (k + 1);
    }
    return 0.65f;
}

void spawnPassenger(int f, int idx) {
    Aircraft& ac = flights[f];
    GatePassenger& p = gatePax[f][idx];
    p.active = true;
    p.walkPhase = 0.0f;
    p.gz = ac.gateZ;
    float pal[6][3] = {
        {0.85f, 0.22f, 0.25f}, {0.18f, 0.48f, 0.85f}, {0.92f, 0.62f, 0.12f},
        {0.55f, 0.22f, 0.72f}, {0.16f, 0.65f, 0.45f}, {0.90f, 0.90f, 0.20f}
    };
    p.r = pal[idx % 6][0]; p.g = pal[idx % 6][1]; p.b = pal[idx % 6][2];

    if (ac.state == BOARDING) {
        p.isBoarding = true;
        p.phase = 0;
        p.x = -9.6f;
        p.y = 0.08f;
        p.z = ac.gateZ + 3.8f;
    } else {
        p.isBoarding = false;
        p.phase = 1;
        p.x = DOOR_X;
        p.y = 0.65f;
        p.z = ac.gateZ + 0.6f;
    }
}

void updateGatePassengers() {
    const float SP = 0.03f;
    for (int f = 0; f < NF; f++) {
        Aircraft& ac = flights[f];
        if (ac.state != BOARDING && ac.state != DEBOARDING) continue;

        paxTimer[f] += 0.02f;
        if (paxTimer[f] >= 0.85f && ac.passengersProcessed < PAX) {
            spawnPassenger(f, ac.passengersProcessed);
            ac.passengersProcessed++;
            paxTimer[f] = 0.0f;
        }

        int stillWalking = 0;
        for (int i = 0; i < PAX; i++) {
            GatePassenger& p = gatePax[f][i];
            if (!p.active) continue;
            stillWalking++;
            p.walkPhase += 0.18f;
            float gz = p.gz;

            if (p.isBoarding) {
                if (p.phase == 0) {
                    p.x += SP; p.y = 0.08f;
                    if (p.x >= DOOR_X) { p.x = DOOR_X; p.phase = 1; }
                } else if (p.phase == 1) {
                    p.z -= SP;
                    p.y = stairHeight(p.z - gz);
                    if (p.z <= gz + 0.95f) p.phase = 2;
                } else {
                    p.z -= SP; p.y = 0.65f;
                    if (p.z <= gz + 0.55f) p.active = false;
                }
            } else {
                if (p.phase == 1) {
                    p.z += SP;
                    p.y = stairHeight(p.z - gz);
                    if (p.z >= gz + 3.8f) { p.phase = 2; p.z = gz + 3.8f; p.y = 0.08f; }
                } else {
                    p.x -= SP; p.y = 0.08f;
                    if (p.x <= -9.6f) p.active = false;
                }
            }
        }

        if (ac.passengersProcessed >= PAX && stillWalking == 0) {
            if (ac.state == BOARDING) {
                buildTaxiOutRoute(f);
                ac.state = TAXI_TO_RUNWAY;
            } else {
                ac.state = PARKED_AT_GATE;
                ac.manualSpeed = -1.0f;
                ac.wait = 1000.0f + f * 250.0f;
            }
        }
    }
}

void updateFlights() {
    for (int i = 0; i < NF; i++) {
        Aircraft& ac = flights[i];
        switch (ac.state) {
            case PARKED_AT_GATE:
                ac.speed = 0.0f;
                ac.pitch = 0.0f;
                if (autoMode && ac.wait > 0.0f) {
                    ac.wait -= 1.0f;
                    if (ac.wait <= 0.0f) startBoarding(i);
                }
                break;

            case BOARDING:
            case DEBOARDING:
                ac.speed = 0.0f;
                ac.pitch = 0.0f;
                break;

            case TAXI_TO_RUNWAY:
                if (ac.hold) break;
                if (ac.wp == ac.rn - 1 && !ac.cleared) {
                    if (!isRunwayClear(i)) break;
                    ac.cleared = true;
                }
                if (isBlockedAhead(i)) break;
                {
                    float spd = (ac.manualSpeed >= 0.0f) ? ac.manualSpeed : taxiSpeed(ac);
                    ac.speed = spd;
                    if (followRoute(ac, spd)) { ac.state = LINEUP; ac.wait = 45.0f; }
                }
                break;

            case LINEUP:
                if (ac.hold) break;
                {
                    float d = angleDiff(0.0f, ac.yaw);
                    if (fabsf(d) > 1.0f) {
                        ac.yaw += (d > 0.0f) ? 3.0f : -3.0f;
                        normalizeYaw(ac);
                    } else {
                        ac.yaw = 0.0f;
                        if (ac.wait > 0.0f) ac.wait -= 1.0f;
                        else {
                            ac.speed = (ac.manualSpeed >= 0.0f) ? ac.manualSpeed : 0.05f;
                            ac.state = TAKEOFF_ROLL;
                        }
                    }
                }
                break;

            case TAKEOFF_ROLL:
                if (ac.hold) break;
                if (ac.manualSpeed >= 0.0f) {
                    ac.speed = ac.manualSpeed;
                } else {
                    ac.speed += 0.003f;
                    if (ac.speed > 0.55f) ac.speed = 0.55f;
                }
                ac.z += ac.speed;
                if (ac.z >= 10.0f) ac.state = CLIMB;
                break;

            case CLIMB:
                if (ac.pitch < 18.0f) ac.pitch += 0.4f;
                if (ac.manualSpeed >= 0.0f) {
                    ac.speed = ac.manualSpeed;
                } else if (ac.speed < 0.55f) {
                    ac.speed += 0.003f;
                }
                ac.z += ac.speed;
                ac.y += ac.speed * sin(ac.pitch * 3.14159f / 180.0f);
                if (ac.y >= 19.0f) {
                    ac.state = IN_AIR;
                    ac.manualSpeed = -1.0f;
                    ac.wait = 1400.0f + i * 300.0f;
                }
                break;

            case IN_AIR:
                if (autoMode) {
                    if (ac.wait > 0.0f) ac.wait -= 1.0f;
                    else if (isRunwayClear(i)) startLanding(i);
                }
                break;

            case APPROACH:
                ac.pitch = -7.0f;
                {
                    float spd = (ac.manualSpeed >= 0.0f) ? ac.manualSpeed : 0.22f;
                    ac.speed = spd;
                    ac.z += spd;
                }
                if (ac.y > 0.85f) ac.y -= 0.0476f;
                if (ac.y <= 0.85f) { ac.y = 0.85f; ac.state = TOUCHDOWN; }
                break;

            case TOUCHDOWN:
                if (ac.pitch < 0.0f) ac.pitch += 0.5f;
                else ac.pitch = 0.0f;
                if (ac.manualSpeed >= 0.0f) {
                    ac.speed = ac.manualSpeed;
                    ac.z += ac.speed;
                    if (ac.z >= EXIT_Z[ac.exitIdx]) { buildTaxiInRoute(i); ac.state = TAXI_TO_GATE; }
                } else if (ac.speed > 0.16f) {
                    ac.speed -= 0.0035f;
                    if (ac.speed < 0.16f) ac.speed = 0.16f;
                    ac.z += ac.speed;
                } else {
                    buildTaxiInRoute(i);
                    ac.state = TAXI_TO_GATE;
                }
                break;

            case TAXI_TO_GATE:
                if (ac.hold) break;
                if (ac.wp < ac.rn) {
                    if (isBlockedAhead(i)) break;
                    float spd = (ac.manualSpeed >= 0.0f) ? ac.manualSpeed : taxiSpeed(ac);
                    ac.speed = spd;
                    followRoute(ac, spd);
                } else {
                    if (ac.yaw < 90.0f) { ac.yaw += 3.0f; if (ac.yaw > 90.0f) ac.yaw = 90.0f; }
                    else {
                        ac.yaw = 90.0f;
                        ac.speed = 0.0f;
                        ac.manualSpeed = -1.0f;
                        ac.passengersProcessed = 0;
                        paxTimer[i] = 0.5f;
                        for (int k = 0; k < PAX; k++) gatePax[i][k].active = false;
                        ac.state = DEBOARDING;
                    }
                }
                break;
        }
    }
}

void updateWindowTitle() {
    char title[640];
    sprintf(title, "SkyPort 3D | Sel:[%s %s%s] | 1:%s(%s) 2:%s(%s) 3:%s(%s) 4:%s(%s) | RWY:%s | WX:%s | SND:%s | AUTO:%s%s",
            flights[selectedFlight].code, getShortState(flights[selectedFlight].state),
            flights[selectedFlight].hold ? " HOLD" : "",
            flights[0].code, getShortState(flights[0].state),
            flights[1].code, getShortState(flights[1].state),
            flights[2].code, getShortState(flights[2].state),
            flights[3].code, getShortState(flights[3].state),
            isRunwayClear(-1) ? "FREE" : "BUSY",
            getWeatherLabel(),
            soundOn ? "ON" : "OFF",
            autoMode ? "ON" : "OFF",
            isPaused ? " [PAUSED]" : "");
    SetWindowTextA(g_hwnd, title);
}

void updateSimulation() {
    updateContinuousAudio();
    if (isPaused) return;

    animTick++;
    cloudOffset  += 0.015f;
    radarAngle   += 1.8f;
    arrowBob     += 0.08f;
    seaWavePhase += 0.06f;
    updateRain();
    shipZ        += 0.03f;
    ship2Z       -= 0.022f;
    if (shipZ  >  130.0f) shipZ  = -130.0f;
    if (ship2Z < -130.0f) ship2Z =  130.0f;
    if (radarAngle >= 360.0f) radarAngle -= 360.0f;

    for (int i = 0; i < 5; i++) {
        sidewalkPeople[i].z += sidewalkPeople[i].speed * sidewalkPeople[i].dir;
        sidewalkPeople[i].walkPhase += 0.14f;
        if (sidewalkPeople[i].z >  38.0f) sidewalkPeople[i].dir = -1;
        if (sidewalkPeople[i].z < -38.0f) sidewalkPeople[i].dir = 1;
    }

    updateTerminalPassengers();

    for (int i = 0; i < 3; i++) {
        gveh[i].z += gveh[i].speed;
        if (gveh[i].z >  36.0f) gveh[i].speed = -fabsf(gveh[i].speed);
        if (gveh[i].z < -36.0f) gveh[i].speed =  fabsf(gveh[i].speed);
    }

    for (int i = 0; i < 11; i++) {
        float lim = (i < 8) ? 140.0f : 56.0f;
        cars[i].z += cars[i].speed;
        if (cars[i].z >  lim) cars[i].z = -lim;
        if (cars[i].z < -lim) cars[i].z =  lim;
    }

    updateGatePassengers();
    updateFlights();
    updateWindowTitle();
}

// =====================================================================
//  initialisation
// =====================================================================

void setCar(int i, float x, float z, float s, float r, float g, float b) {
    cars[i].x = x; cars[i].z = z; cars[i].speed = s;
    cars[i].r = r; cars[i].g = g; cars[i].b = b;
}

void initTraffic() {
    setCar(0, -45.5f, -120.0f,  0.16f, 0.85f, 0.15f, 0.15f);
    setCar(1, -45.5f,  -60.0f,  0.20f, 0.15f, 0.35f, 0.80f);
    setCar(2, -45.5f,    0.0f,  0.14f, 0.90f, 0.75f, 0.15f);
    setCar(3, -45.5f,   70.0f,  0.18f, 0.85f, 0.85f, 0.88f);
    setCar(4, -42.5f, -100.0f, -0.17f, 0.20f, 0.55f, 0.35f);
    setCar(5, -42.5f,  -30.0f, -0.13f, 0.12f, 0.12f, 0.14f);
    setCar(6, -42.5f,   40.0f, -0.20f, 0.80f, 0.40f, 0.10f);
    setCar(7, -42.5f,  110.0f, -0.15f, 0.55f, 0.20f, 0.70f);
    setCar(8,  -17.7f, -30.0f,  0.06f, 0.95f, 0.80f, 0.10f);
    setCar(9,  -17.7f,  10.0f,  0.05f, 0.85f, 0.85f, 0.88f);
    setCar(10, -16.3f,  25.0f, -0.05f, 0.15f, 0.35f, 0.80f);
}

void initFlights() {
    const char* codes[NF] = { "BG-101", "SQ-309", "EK-582", "QR-774" };
    float col[NF][3] = {
        {0.12f, 0.34f, 0.72f}, {0.85f, 0.58f, 0.10f}, {0.82f, 0.16f, 0.22f}, {0.15f, 0.62f, 0.42f}
    };
    float waitInit[NF] = { 60.0f, 1000.0f, 420.0f, 1300.0f };

    for (int i = 0; i < NF; i++) {
        Aircraft& a = flights[i];
        a.code = codes[i];
        a.gateX = GATE_X;
        a.gateZ = GATE_Z[i];
        a.stripeR = col[i][0]; a.stripeG = col[i][1]; a.stripeB = col[i][2];
        a.passengersProcessed = 0;
        a.exitIdx = i % 2;
        a.wait = waitInit[i];
        a.rn = 0; a.wp = 0;
        a.cleared = false;
        a.hold = false;
        a.manualSpeed = -1.0f;
        a.x = GATE_X; a.y = 0.85f; a.z = GATE_Z[i];
        a.yaw = 90.0f; a.pitch = 0.0f; a.speed = 0.0f;
        a.state = PARKED_AT_GATE;
        paxTimer[i] = 0.0f;
        for (int k = 0; k < PAX; k++) gatePax[i][k].active = false;
    }
    flights[2].state = IN_AIR; flights[2].y = 18.0f;
    flights[3].state = IN_AIR; flights[3].y = 18.0f;
}

// =====================================================================
//  lighting and rendering
// =====================================================================

void setupLightingAndFog() {
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT, GL_AMBIENT_AND_DIFFUSE);

    GLfloat matSpecular[]  = { 0.40f, 0.40f, 0.40f, 1.0f };
    GLfloat lightDir[]     = { 0.45f, 0.80f, 0.60f, 0.0f };
    GLfloat dayDiffuse[]   = { 0.98f, 0.96f, 0.90f, 1.0f };
    GLfloat nightDiffuse[] = { 0.42f, 0.48f, 0.68f, 1.0f };
    GLfloat ambientLight[] = { isNight ? 0.30f : 0.38f, isNight ? 0.32f : 0.40f, isNight ? 0.44f : 0.42f, 1.0f };

    GLfloat skyColor[4];
    if (isNight) {
        glEnable(GL_LIGHT1);
        GLfloat apronLightPos[] = { -6.0f, 7.0f, 0.0f, 1.0f };
        GLfloat warmFlood[]     = { 0.65f, 0.58f, 0.40f, 1.0f };
        glLightfv(GL_LIGHT1, GL_POSITION, apronLightPos);
        glLightfv(GL_LIGHT1, GL_DIFFUSE, warmFlood);
        skyColor[0] = 0.07f; skyColor[1] = 0.11f; skyColor[2] = 0.24f; skyColor[3] = 1.0f;
    } else {
        glDisable(GL_LIGHT1);
        skyColor[0] = 0.45f; skyColor[1] = 0.76f; skyColor[2] = 0.96f; skyColor[3] = 1.0f;
    }

    float wDim = 1.0f;
    if (weather & 1) {
        wDim = 0.65f;
        if (isNight) { skyColor[0] = 0.05f; skyColor[1] = 0.07f; skyColor[2] = 0.12f; }
        else         { skyColor[0] = 0.50f; skyColor[1] = 0.55f; skyColor[2] = 0.60f; }
    }
    if (weather & 2) {
        wDim = 0.75f;
        if (isNight) { skyColor[0] = 0.10f; skyColor[1] = 0.12f; skyColor[2] = 0.18f; }
        else         { skyColor[0] = 0.72f; skyColor[1] = 0.75f; skyColor[2] = 0.78f; }
    }
    GLfloat wDiffuse[4];
    for (int k = 0; k < 3; k++) wDiffuse[k] = (isNight ? nightDiffuse[k] : dayDiffuse[k]) * wDim;
    wDiffuse[3] = 1.0f;

    glMaterialfv(GL_FRONT, GL_SPECULAR, matSpecular);
    glMaterialf(GL_FRONT, GL_SHININESS, 36.0f);
    glLightfv(GL_LIGHT0, GL_POSITION, lightDir);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, wDiffuse);
    glLightfv(GL_LIGHT0, GL_AMBIENT, ambientLight);
    glClearColor(skyColor[0], skyColor[1], skyColor[2], skyColor[3]);

    glEnable(GL_FOG);
    glFogi(GL_FOG_MODE, GL_LINEAR);
    glFogfv(GL_FOG_COLOR, skyColor);
    float fogStart = 260.0f, fogEnd = 520.0f;
    if (weather & 2)      { fogStart = 15.0f;  fogEnd = 170.0f; }
    else if (weather & 1) { fogStart = 100.0f; fogEnd = 330.0f; }
    glFogf(GL_FOG_START, fogStart);
    glFogf(GL_FOG_END, fogEnd);
}

// =====================================================================
//  HUD (2D text on top of the 3D scene, Win32 WGL bitmap font)
// =====================================================================

void initFont(HDC hdc) {
    HFONT font = CreateFontA(-16, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                             ANSI_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                             ANTIALIASED_QUALITY, FF_DONTCARE | DEFAULT_PITCH, "Consolas");
    HFONT old = (HFONT)SelectObject(hdc, font);
    g_fontBase = glGenLists(96);
    wglUseFontBitmapsA(hdc, 32, 96, g_fontBase);
    SelectObject(hdc, old);
    DeleteObject(font);
}

void drawText2D(float x, float y, const char* text) {
    glRasterPos2f(x, y);
    glListBase(g_fontBase - 32);
    glCallLists((GLsizei)strlen(text), GL_UNSIGNED_BYTE, text);
}

void drawHUD() {
    if (!showHUD) return;

    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
    glOrtho(0, g_winW, 0, g_winH, -1, 1);
    glMatrixMode(GL_MODELVIEW);  glPushMatrix(); glLoadIdentity();

    glDisable(GL_LIGHTING);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_FOG);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    const Aircraft& a = flights[selectedFlight];
    char buf[160];
    float top = (float)g_winH;

    glColor4f(0.0f, 0.0f, 0.0f, 0.55f);
    glBegin(GL_QUADS);
    glVertex2f(8, top - 8);   glVertex2f(355, top - 8);
    glVertex2f(355, top - 168); glVertex2f(8, top - 168);
    glVertex2f(8, 8);         glVertex2f((float)g_winW - 8, 8);
    glVertex2f((float)g_winW - 8, 54); glVertex2f(8, 54);
    glEnd();

    glColor3f(1.0f, 0.95f, 0.25f);
    sprintf(buf, "Flight  : %s  (%d/%d)", a.code, selectedFlight + 1, NF);
    drawText2D(18, top - 28, buf);
    sprintf(buf, "Status  : %s%s", getShortState(a.state), a.hold ? " (HOLD)" : "");
    drawText2D(18, top - 48, buf);
    sprintf(buf, "Altitude: %.0f m", a.y > 0.9f ? a.y * 10.0f : 0.0f);
    drawText2D(18, top - 68, buf);

    float spd = activeSpeed(a);
    sprintf(buf, "Speed   : %.0f km/h (%s)", spd * 1000.0f, a.manualSpeed >= 0.0f ? "MAN" : "AUTO");
    drawText2D(18, top - 88, buf);

    glColor3f(isRunwayClear(-1) ? 0.3f : 1.0f, isRunwayClear(-1) ? 1.0f : 0.3f, 0.3f);
    sprintf(buf, "Runway  : %s   Auto: %s   %s", isRunwayClear(-1) ? "FREE" : "BUSY",
            autoMode ? "ON" : "OFF", isNight ? "NIGHT" : "DAY");
    drawText2D(18, top - 108, buf);

    glColor3f(0.65f, 0.90f, 1.0f);
    sprintf(buf, "Weather : %s   Sound: %s", getWeatherLabel(), soundOn ? "ON" : "OFF");
    drawText2D(18, top - 128, buf);

    glColor3f(0.80f, 0.90f, 1.0f);
    drawText2D(18, 16, "1-4 Select  T Takeoff  L Land  E Exit  H Hold  +/- Speed  G Gate  V Immig  F Follow  R Weather  M Sound  N Night");

    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_LIGHTING);
    glEnable(GL_FOG);

    glMatrixMode(GL_PROJECTION); glPopMatrix();
    glMatrixMode(GL_MODELVIEW);  glPopMatrix();
}

void renderScene() {
    setupLightingAndFog();
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glLoadIdentity();

    float radY = camAngleY * 3.14159f / 180.0f;
    float radX = camAngleX * 3.14159f / 180.0f;
    float eyeX = camDist * cos(radX) * sin(radY);
    float eyeY = camDist * sin(radX);
    float eyeZ = camDist * cos(radX) * cos(radY);

    float tx = 8.0f, ty = 1.5f, tz = 0.0f;
    if (immCam) {
        tx = -11.8f;
        ty = 1.3f;
        tz = 0.0f;
    } else if (followCam && flights[selectedFlight].state != IN_AIR) {
        tx = flights[selectedFlight].x;
        ty = flights[selectedFlight].y + 1.0f;
        tz = flights[selectedFlight].z;
    }

    gluLookAt(tx + eyeX, ty + eyeY, tz + eyeZ,
              tx, ty, tz,
              0.0f, 1.0f, 0.0f);

    glGetDoublev(GL_MODELVIEW_MATRIX, g_mv);
    glGetDoublev(GL_PROJECTION_MATRIX, g_pr);
    glGetIntegerv(GL_VIEWPORT, g_vp);
    g_tx = tx; g_ty = ty; g_tz = tz;

    glCallList(listStatic[isNight ? 1 : 0]);

    drawSeaDynamic();
    drawAirfieldAidsDynamic();
    drawTowerTop();
    drawSunMoonStars();
    drawClouds();

    for (int i = 0; i < 3; i++) drawGroundVehicle(gveh[i]);
    for (int i = 0; i < 11; i++) drawCar(cars[i]);

    for (int i = 0; i < NF; i++) {
        if (flights[i].state == BOARDING || flights[i].state == DEBOARDING) {
            drawBoardingStairs(flights[i].gateX, flights[i].gateZ);
        }
    }

    drawAllPassengers();

    for (int i = 0; i < NF; i++) {
        if (flights[i].state != IN_AIR) {
            drawAirplaneModel(flights[i], i == selectedFlight);
        }
    }

    drawRain();
    drawHUD();
}

int pickAircraft(int mx, int my) {
    double sx, sy, sz, ex, ey, ez;
    float mouseY = (float)(g_vp[3] - my);
    int best = -1;
    float bestD = 1e9f;
    for (int i = 0; i < NF; i++) {
        const Aircraft& a = flights[i];
        if (a.state == IN_AIR) continue;
        if (!gluProject(a.x, a.y + 0.3, a.z, g_mv, g_pr, g_vp, &sx, &sy, &sz)) continue;
        if (sz < 0.0 || sz > 1.0) continue;
        gluProject(a.x + 3.2, a.y + 0.3, a.z, g_mv, g_pr, g_vp, &ex, &ey, &ez);
        float rad = sqrtf((float)((ex - sx) * (ex - sx) + (ey - sy) * (ey - sy)));
        if (rad < 24.0f) rad = 24.0f;
        float d = sqrtf((float)((sx - mx) * (sx - mx) + (sy - mouseY) * (sy - mouseY)));
        if (d < rad && d < bestD) { bestD = d; best = i; }
    }
    return best;
}

bool g_dragging = false;
int  g_lastMX = 0, g_lastMY = 0;

void setupProjection(int w, int h) {
    if (h == 0) h = 1;
    glViewport(0, 0, w, h);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(45.0f, (double)w / (double)h, 0.5, 800.0);
    glMatrixMode(GL_MODELVIEW);
}

// =====================================================================
//  window and input
// =====================================================================

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_SIZE:
            g_winW = LOWORD(lParam); g_winH = HIWORD(lParam);
            if (g_winH == 0) g_winH = 1;
            setupProjection(g_winW, g_winH);
            return 0;

        case WM_LBUTTONDOWN: {
            int idx = pickAircraft(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            if (idx != -1) {
                selectedFlight = idx;
                updateWindowTitle();
            }
            return 0;
        }

        case WM_RBUTTONDOWN:
            g_dragging = true;
            g_lastMX = GET_X_LPARAM(lParam);
            g_lastMY = GET_Y_LPARAM(lParam);
            SetCapture(hwnd);
            return 0;

        case WM_RBUTTONUP:
            g_dragging = false;
            ReleaseCapture();
            return 0;

        case WM_MOUSEMOVE:
            if (g_dragging) {
                int mx = GET_X_LPARAM(lParam);
                int my = GET_Y_LPARAM(lParam);
                camAngleY += (float)(mx - g_lastMX) * 0.35f;
                camAngleX += (float)(my - g_lastMY) * 0.35f;
                if (camAngleX > 75.0f) camAngleX = 75.0f;
                if (camAngleX < 5.0f)  camAngleX = 5.0f;
                g_lastMX = mx;
                g_lastMY = my;
            }
            return 0;

        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            camDist -= (delta > 0 ? 1.0f : -1.0f) * (4.0f + camDist * 0.04f);
            if (camDist < 4.0f)   camDist = 4.0f;
            if (camDist > 200.0f) camDist = 200.0f;
            return 0;
        }

        case WM_KEYDOWN:
            if (wParam == VK_LEFT)  camAngleY -= 4.0f;
            if (wParam == VK_RIGHT) camAngleY += 4.0f;
            if (wParam == VK_UP)    camAngleX += 4.0f;
            if (wParam == VK_DOWN)  camAngleX -= 4.0f;
            if (wParam == 'W')      camDist   -= 2.0f + camDist * 0.03f;
            if (wParam == 'S')      camDist   += 2.0f + camDist * 0.03f;

            if (camAngleX > 75.0f) camAngleX = 75.0f;
            if (camAngleX < 5.0f)  camAngleX = 5.0f;
            if (camDist < 4.0f)    camDist   = 4.0f;
            if (camDist > 200.0f)  camDist   = 200.0f;

            if (wParam == '1') selectedFlight = 0;
            if (wParam == '2') selectedFlight = 1;
            if (wParam == '3') selectedFlight = 2;
            if (wParam == '4') selectedFlight = 3;

            if (wParam == VK_OEM_PLUS || wParam == VK_ADD)         adjustSelectedSpeed( 0.04f);
            if (wParam == VK_OEM_MINUS || wParam == VK_SUBTRACT)   adjustSelectedSpeed(-0.04f);
            if (wParam == '0' || wParam == VK_NUMPAD0)             resetSelectedSpeed();

            if (wParam == 'T') {
                if (flights[selectedFlight].state == PARKED_AT_GATE) startBoarding(selectedFlight);
            }
            if (wParam == 'L') {
                if (flights[selectedFlight].state == IN_AIR && isRunwayClear(selectedFlight))
                    startLanding(selectedFlight);
            }
            if (wParam == 'E') flights[selectedFlight].exitIdx = 1 - flights[selectedFlight].exitIdx;
            if (wParam == 'H') flights[selectedFlight].hold = !flights[selectedFlight].hold;
            if (wParam == 'R') weather = (weather + 1) % 4;
            if (wParam == 'M') soundOn = !soundOn;
            if (wParam == 'G') {
                immCam    = false;
                followCam = true;
                camDist   = 16.0f;
                camAngleY = 20.0f;
                camAngleX = 22.0f;
            }
            if (wParam == 'V') {
                immCam    = true;
                followCam = false;
                camDist   = 14.0f;
                camAngleY = 78.0f;
                camAngleX = 26.0f;
            }
            if (wParam == 'I') showHUD   = !showHUD;
            if (wParam == 'A') autoMode  = !autoMode;
            if (wParam == 'F') {
                immCam    = false;
                followCam = !followCam;
            }
            if (wParam == 'N') {
                isNight = !isNight;
                buildStaticLists();
            }
            if (wParam == VK_SPACE) isPaused = !isPaused;
            updateWindowTitle();
            return 0;

        case WM_CHAR:
            if (wParam == '+' || wParam == '=') adjustSelectedSpeed( 0.04f);
            if (wParam == '-')                  adjustSelectedSpeed(-0.04f);
            if (wParam == '0')                  resetSelectedSpeed();
            updateWindowTitle();
            return 0;

        case WM_DESTROY:
        case WM_CLOSE:
            shutdownContinuousAudio();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int) {
    WNDCLASSA wc = {0};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = "SkyPort3DClass";
    wc.style = CS_OWNDC;
    RegisterClassA(&wc);

    g_hwnd = CreateWindowA("SkyPort3DClass",
                           "SkyPort 3D - Large Realistic Airport",
                           WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                           60, 40, 1200, 760, NULL, NULL, hInst, NULL);

    HDC hdc = GetDC(g_hwnd);
    PIXELFORMATDESCRIPTOR pfd = { sizeof(pfd), 1, PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER,
                                  PFD_TYPE_RGBA, 32, 0,0,0,0,0,0,0,0,0,0,0,0,0, 24, 8, 0, PFD_MAIN_PLANE, 0,0,0,0 };
    SetPixelFormat(hdc, ChoosePixelFormat(hdc, &pfd), &pfd);
    HGLRC hrc = wglCreateContext(hdc);
    wglMakeCurrent(hdc, hrc);

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_NORMALIZE);
    setupProjection(1200, 760);

    initFont(hdc);
    createTextures();
    initRain();
    initContinuousAudio();
    initFlights();
    initTraffic();
    initTerminalPassengers();
    buildStaticLists();

    MSG msg;
    while (true) {
        while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                shutdownContinuousAudio();
                return 0;
            }
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        updateSimulation();
        renderScene();
        SwapBuffers(hdc);
        Sleep(16);
    }
}
