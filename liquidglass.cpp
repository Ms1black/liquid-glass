#define GL_SILENCE_DEPRECATION
#ifdef __APPLE__
  #include <GL/glew.h>
  #include <GLUT/glut.h>
#else
  #include "glew.h"
  #include "glut.h"
#endif

#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>

static int   gWidth  = 1280;
static int   gHeight = 800;

static float gCenterX = 0.5f;
static float gCenterY = 0.5f;
static float gTargetX = 0.5f;
static float gTargetY = 0.5f;

static float gSize       = 0.32f;
static float gRadius     = 0.22f;
static float gPower      = 5.0f;
static float gRefract    = 0.18f;
static float gChroma     = 0.015f;
static float gBlur       = 3.0f;
static float gHighlight  = 1.0f;
static float gNoise      = 0.02f;
static int   gScene      = 4;

static float gTime       = 0.0f;

static GLuint gQuadVAO   = 0;
static GLuint gQuadVBO   = 0;
static GLuint gProgBG    = 0;
static GLuint gProgGlass = 0;
static GLuint gFBO       = 0;
static GLuint gFBOTex    = 0;

static GLuint gPhotoTex    = 0;
static int    gPhotoWidth  = 1;
static int    gPhotoHeight = 1;

static GLuint loadTGADirect(const char* filename, int& w, int& h) {
    FILE* f = fopen(filename, "rb");
    if (!f) {
        fprintf(stderr, "WARNING: Cannot open %s (Background will be black)\n", filename);
        return 0;
    }

    unsigned char header[18];
    if (fread(header, 1, 18, f) != 18) {
        fclose(f);
        return 0;
    }

    if (header[2] != 2) {
        fprintf(stderr, "WARNING: %s is not an uncompressed TGA (type 2).\n"
                        "Please save TGA without RLE compression.\n", filename);
        fclose(f);
        return 0;
    }

    w = header[12] | (header[13] << 8);
    h = header[14] | (header[15] << 8);
    int bpp = header[16];

    if (bpp != 24 && bpp != 32) {
        fprintf(stderr, "WARNING: Only 24 or 32-bit TGA is supported\n");
        fclose(f);
        return 0;
    }

    int idLength = header[0];
    if (idLength > 0) fseek(f, idLength, SEEK_CUR);

    int bytesPerPixel = bpp / 8;
    int imageSize = w * h * bytesPerPixel;
    unsigned char* fileData = new unsigned char[imageSize];

    if (fread(fileData, 1, imageSize, f) != (size_t)imageSize) {
        delete[] fileData;
        fclose(f);
        return 0;
    }
    fclose(f);

    bool isTopDown = (header[17] & 0x20) != 0;
    unsigned char* rgb = new unsigned char[w * h * 3];

    for (int y = 0; y < h; ++y) {
        int srcY = isTopDown ? (h - 1 - y) : y;
        for (int x = 0; x < w; ++x) {
            int srcIdx = (srcY * w + x) * bytesPerPixel;
            int dstIdx = (y * w + x) * 3;
            rgb[dstIdx + 0] = fileData[srcIdx + 2];
            rgb[dstIdx + 1] = fileData[srcIdx + 1];
            rgb[dstIdx + 2] = fileData[srcIdx + 0];
        }
    }
    delete[] fileData;

    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, rgb);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    delete[] rgb;
    printf("Loaded TGA: %s (%dx%d)\n", filename, w, h);
    return tex;
}


static const char* kVertexShader = R"GLSL(
#version 120
attribute vec2 a_pos;
varying   vec2 v_uv;
void main() {
    v_uv = a_pos * 0.5 + 0.5;
    gl_Position = vec4(a_pos, 0.0, 1.0);
}
)GLSL";

static const char* kBackgroundShader = R"GLSL(
#version 120
varying vec2 v_uv;
uniform vec2  u_res;
uniform float u_time;
uniform int   u_scene;

uniform sampler2D u_photo;
uniform vec2      u_photo_res;

float grid(vec2 uv) {
    vec2 g = abs(fract(uv * 12.0) - 0.5);
    return smoothstep(0.02, 0.0, min(g.x, g.y));
}

float textBlocks(vec2 uv) {
    float rows = 18.0;
    float y    = floor(uv.y * rows);
    float seed = fract(sin(y * 12.9898) * 43758.5453);
    float lineW = 0.5 + 0.45 * seed;
    float inLine = step(uv.x, lineW) * step(0.1, uv.x);
    float chars  = step(0.5, fract(uv.x * 60.0 + seed * 10.0));
    float rowMask = step(0.15, fract(uv.y * rows));
    return inLine * chars * rowMask;
}

vec3 gradientScene(vec2 uv) {
    vec3 a = vec3(0.95, 0.45, 0.65);
    vec3 b = vec3(0.35, 0.55, 0.95);
    vec3 c = vec3(0.95, 0.85, 0.45);
    float t = uv.x + 0.3 * sin(uv.y * 6.28 + u_time * 0.3);
    vec3 col = mix(a, b, smoothstep(0.0, 0.6, t));
    col = mix(col, c, smoothstep(0.5, 1.0, t * 0.8 + uv.y * 0.3));
    return col;
}

vec3 photoMock(vec2 uv) {
    vec3 sky = mix(vec3(0.95, 0.7, 0.4), vec3(0.4, 0.55, 0.85), uv.y);
    float mt = step(0.45 + 0.08 * sin(uv.x * 8.0) + 0.04 * sin(uv.x * 30.0), uv.y);
    vec3 mountCol = mix(vec3(0.25, 0.2, 0.35), vec3(0.5, 0.45, 0.55), uv.y * 0.7);
    vec3 col = mix(mountCol, sky, mt);
    if (uv.y < 0.35) {
        float ripple = sin(uv.x * 40.0 + u_time)
                     * sin(uv.y * 60.0 + u_time * 0.7) * 0.5 + 0.5;
        col = mix(vec3(0.1, 0.2, 0.35), vec3(0.4, 0.5, 0.7), ripple * 0.5 + 0.2);
    }
    float sun = smoothstep(0.06, 0.0, distance(uv, vec2(0.7, 0.6)));
    col += sun * vec3(1.0, 0.8, 0.5);
    return col;
}

void main() {
    vec2 uv = v_uv;
    vec3 col;

    if (u_scene == 0) {
        col = vec3(0.05, 0.06, 0.09);
        col += vec3(0.3, 0.7, 0.9) * grid(uv + vec2(0.0, u_time * 0.02)) * 0.5;
    } else if (u_scene == 1) {
        col = vec3(0.96, 0.94, 0.90);
        col = mix(col, vec3(0.1, 0.1, 0.15), textBlocks(uv) * 0.85);
        if (uv.y > 0.85 && uv.y < 0.95 && uv.x > 0.1 && uv.x < 0.7) {
            col = mix(col, vec3(0.05, 0.05, 0.1), step(0.5, fract(uv.x * 25.0)));
        }
    } else if (u_scene == 2) {
        col = gradientScene(uv);
    } else if (u_scene == 3) {
        col = photoMock(uv);
    } else if (u_scene == 4) {
        vec2 screenPixel = v_uv * u_res;
        vec2 imageStart  = (u_res - u_photo_res) * 0.5;
        vec2 photoUV     = (screenPixel - imageStart) / u_photo_res;
        if (photoUV.x < 0.0 || photoUV.x > 1.0 || photoUV.y < 0.0 || photoUV.y > 1.0) {
            col = vec3(0.05, 0.05, 0.08);
        } else {
            col = texture2D(u_photo, photoUV).rgb;
        }
    }

    gl_FragColor = vec4(col, 1.0);
}
)GLSL";

static const char* kGlassShader = R"GLSL(
#version 120

varying vec2 v_uv;

uniform sampler2D u_bg;
uniform vec2  u_res;
uniform vec2  u_center;
uniform float u_size;
uniform float u_radius;
uniform float u_power;
uniform float u_refract;
uniform float u_chroma;
uniform float u_blur;
uniform float u_hi;
uniform float u_noise;
uniform float u_time;
uniform float u_aspect;

float sdSquircle(vec2 p, vec2 hs, float n) {
    vec2 q = abs(p) / hs;
    float k = pow(pow(q.x, n) + pow(q.y, n), 1.0 / n);
    return (k - 1.0) * min(hs.x, hs.y);
}
float sdRoundedSquircle(vec2 p, vec2 hs, float r, float n) {
    return sdSquircle(p, hs - vec2(r), n) - r;
}

vec3 blurBg(vec2 uv, float radius) {
    if (radius < 0.01) return texture2D(u_bg, uv).rgb;
    vec2 px = radius / u_res;
    float w0 = 0.227027; float w1 = 0.194594; float w2 = 0.121622;
    float w3 = 0.054054; float w4 = 0.016216;
    vec3 sum = texture2D(u_bg, uv).rgb * w0;
    sum += texture2D(u_bg, uv + vec2( px.x, 0.0)).rgb * w1;
    sum += texture2D(u_bg, uv - vec2( px.x, 0.0)).rgb * w1;
    sum += texture2D(u_bg, uv + vec2(0.0,  px.y)).rgb * w1;
    sum += texture2D(u_bg, uv - vec2(0.0,  px.y)).rgb * w1;
    sum += texture2D(u_bg, uv + vec2(2.0*px.x, 0.0)).rgb * w2;
    sum += texture2D(u_bg, uv - vec2(2.0*px.x, 0.0)).rgb * w2;
    sum += texture2D(u_bg, uv + vec2(0.0, 2.0*px.y)).rgb * w2;
    sum += texture2D(u_bg, uv - vec2(0.0, 2.0*px.y)).rgb * w2;
    sum += texture2D(u_bg, uv + vec2(3.0*px.x, 0.0)).rgb * w3;
    sum += texture2D(u_bg, uv - vec2(3.0*px.x, 0.0)).rgb * w3;
    sum += texture2D(u_bg, uv + vec2(0.0, 3.0*px.y)).rgb * w3;
    sum += texture2D(u_bg, uv - vec2(0.0, 3.0*px.y)).rgb * w3;
    sum += texture2D(u_bg, uv + vec2(4.0*px.x, 0.0)).rgb * w4;
    sum += texture2D(u_bg, uv - vec2(4.0*px.x, 0.0)).rgb * w4;
    sum += texture2D(u_bg, uv + vec2(0.0, 4.0*px.y)).rgb * w4;
    sum += texture2D(u_bg, uv - vec2(0.0, 4.0*px.y)).rgb * w4;
    return sum / 1.4;
}

float hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

void main() {
    vec2 uv = v_uv;
    vec2 p  = (uv - u_center);
    p.x *= u_aspect;

    float d = sdRoundedSquircle(p, vec2(u_size), u_radius, u_power);

    if (d > 0.002) {
        gl_FragColor = vec4(texture2D(u_bg, uv).rgb, 1.0);
        return;
    }

    float edgeWidth = u_size * 0.28;
    float edgeMask  = smoothstep(0.0, edgeWidth, -d);
    edgeMask        = pow(1.0 - edgeMask, 1.5);

    vec2 hs = vec2(u_size) - vec2(u_radius);
    vec2 absP = abs(p);
    vec2 nGrad = vec2(
        sign(p.x) * pow(absP.x / hs.x + 1e-5, u_power - 1.0) / hs.x,
        sign(p.y) * pow(absP.y / hs.y + 1e-5, u_power - 1.0) / hs.y
    );
    vec2 n = nGrad / (length(nGrad) + 1e-6);

    float A = u_refract * edgeMask;
    vec2 offset = -n * A;
    offset.x /= u_aspect;

    vec3 c;
    c.r = blurBg(uv + offset * (1.0 + u_chroma * edgeMask), u_blur).r;
    c.g = blurBg(uv + offset,                                u_blur).g;
    c.b = blurBg(uv + offset * (1.0 - u_chroma * edgeMask), u_blur).b;

    vec2 L = normalize(vec2(-1.0, 1.0));
    float rim  = smoothstep(0.0, -u_size * 0.06, d) * (1.0 - smoothstep(-u_size * 0.02, 0.0, d));
    float h1   = pow(max(dot(n,  L), 0.0), 2.0) * rim * edgeMask * u_hi;
    float h2   = pow(max(dot(n, -L), 0.0), 4.0) * rim * edgeMask * u_hi * 0.4;

    float haze = 0.01;
    vec3 col = mix(c, vec3(1.0), haze);

    float grain = (hash(gl_FragCoord.xy + u_time * 60.0) - 0.5) * u_noise * edgeMask;

    col += grain;
    col += vec3(0.95, 0.98, 1.00) * h1;
    col += vec3(1.00, 0.85, 0.70) * h2;

    float edge = smoothstep(0.003, 0.0, d);
    vec3 bgCol = texture2D(u_bg, uv).rgb;
    gl_FragColor = vec4(mix(bgCol, col, edge), 1.0);
}
)GLSL";

static GLuint compileShader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096];
        glGetShaderInfoLog(s, sizeof(log), NULL, log);
        fprintf(stderr, "Shader compile error:\n%s\n", log);
        exit(1);
    }
    return s;
}

static GLuint linkProgram(GLuint vs, GLuint fs) {
    GLuint p = glCreateProgram();
    glAttachShader(p, vs);
    glAttachShader(p, fs);
    glBindAttribLocation(p, 0, "a_pos");
    glLinkProgram(p);
    GLint ok;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096];
        glGetProgramInfoLog(p, sizeof(log), NULL, log);
        fprintf(stderr, "Link error:\n%s\n", log);
        exit(1);
    }
    return p;
}

static void createOrResizeFBO(int w, int h) {
    if (gFBOTex) glDeleteTextures(1, &gFBOTex);
    if (gFBO)    glDeleteFramebuffers(1, &gFBO);

    glGenTextures(1, &gFBOTex);
    glBindTexture(GL_TEXTURE_2D, gFBOTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glGenFramebuffers(1, &gFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, gFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gFBOTex, 0);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        fprintf(stderr, "FBO incomplete!\n");
        exit(1);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

static void createQuad() {
    static const float verts[] = {
        -1.0f, -1.0f,
         1.0f, -1.0f,
        -1.0f,  1.0f,
         1.0f,  1.0f
    };

#ifdef __APPLE__
    if (glGenVertexArraysAPPLE) {
        glGenVertexArraysAPPLE(1, &gQuadVAO);
        glBindVertexArrayAPPLE(gQuadVAO);
    }
#endif

    glGenBuffers(1, &gQuadVBO);
    glBindBuffer(GL_ARRAY_BUFFER, gQuadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, (void*)0);
}

static void setupRC() {
    GLenum err = glewInit();
    if (err != GLEW_OK) {
        fprintf(stderr, "GLEW init failed: %s\n", glewGetErrorString(err));
        exit(1);
    }
    glGetError();

    fprintf(stderr, "OpenGL version: %s\n", glGetString(GL_VERSION));

    GLuint vs       = compileShader(GL_VERTEX_SHADER,   kVertexShader);
    GLuint fsBG     = compileShader(GL_FRAGMENT_SHADER, kBackgroundShader);
    GLuint fsGlass  = compileShader(GL_FRAGMENT_SHADER, kGlassShader);
    gProgBG    = linkProgram(vs, fsBG);
    gProgGlass = linkProgram(vs, fsGlass);
    glDeleteShader(vs);
    glDeleteShader(fsBG);
    glDeleteShader(fsGlass);

    createQuad();
    createOrResizeFBO(gWidth, gHeight);

    gPhotoTex = loadTGADirect("7173ae133bdc0b258926e847f84080dc.tga", gPhotoWidth, gPhotoHeight);

    glClearColor(0.05f, 0.05f, 0.08f, 1.0f);
    glDisable(GL_DEPTH_TEST);
}

static void changeSize(int w, int h) {
    if (h == 0) h = 1;
    gWidth  = w;
    gHeight = h;
    createOrResizeFBO(w, h);
}

static inline void setUniform1f(GLuint prog, const char* name, float v) {
    glUniform1f(glGetUniformLocation(prog, name), v);
}
static inline void setUniform1i(GLuint prog, const char* name, int v) {
    glUniform1i(glGetUniformLocation(prog, name), v);
}
static inline void setUniform2f(GLuint prog, const char* name, float x, float y) {
    glUniform2f(glGetUniformLocation(prog, name), x, y);
}

static void renderScene() {
    gCenterX += (gTargetX - gCenterX) * 0.12f;
    gCenterY += (gTargetY - gCenterY) * 0.12f;

    gTime = glutGet(GLUT_ELAPSED_TIME) * 0.001f;

    glBindFramebuffer(GL_FRAMEBUFFER, gFBO);
    glViewport(0, 0, gWidth, gHeight);
    glClear(GL_COLOR_BUFFER_BIT);

    glUseProgram(gProgBG);
    setUniform2f(gProgBG, "u_res",   (float)gWidth, (float)gHeight);
    setUniform1f(gProgBG, "u_time",  gTime);
    setUniform1i(gProgBG, "u_scene", gScene);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, gPhotoTex);
    setUniform1i(gProgBG, "u_photo", 0);
    setUniform2f(gProgBG, "u_photo_res", (float)gPhotoWidth, (float)gPhotoHeight);

#ifdef __APPLE__
    if (gQuadVAO) glBindVertexArrayAPPLE(gQuadVAO);
#endif
    glBindBuffer(GL_ARRAY_BUFFER, gQuadVBO);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, (void*)0);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, gWidth, gHeight);
    glClear(GL_COLOR_BUFFER_BIT);

    glUseProgram(gProgGlass);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, gFBOTex);
    setUniform1i(gProgGlass, "u_bg", 0);

    setUniform2f(gProgGlass, "u_res",     (float)gWidth, (float)gHeight);
    setUniform2f(gProgGlass, "u_center",  gCenterX, gCenterY);
    setUniform1f(gProgGlass, "u_size",    gSize);
    setUniform1f(gProgGlass, "u_radius",  gRadius);
    setUniform1f(gProgGlass, "u_power",   gPower);
    setUniform1f(gProgGlass, "u_refract", gRefract);
    setUniform1f(gProgGlass, "u_chroma",  gChroma);
    setUniform1f(gProgGlass, "u_blur",    gBlur);
    setUniform1f(gProgGlass, "u_hi",      gHighlight);
    setUniform1f(gProgGlass, "u_noise",   gNoise);
    setUniform1f(gProgGlass, "u_time",    gTime);
    setUniform1f(gProgGlass, "u_aspect",  (float)gWidth / (float)gHeight);

    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glutSwapBuffers();
}

static void idle() {
    glutPostRedisplay();
}

static void mouseMotion(int x, int y) {
    gTargetX =        (float)x / (float)gWidth;
    gTargetY = 1.0f - (float)y / (float)gHeight;
}

static void keyboard(unsigned char key, int, int) {
    switch (key) {
        case 27: exit(0);
        case '1': gScene = 0; break;
        case '2': gScene = 1; break;
        case '3': gScene = 2; break;
        case '4': gScene = 4; break;
        case '[': gBlur    = fmaxf(0.0f, gBlur - 0.5f); break;
        case ']': gBlur    = fminf(8.0f, gBlur + 0.5f); break;
        case '-': gSize    = fmaxf(0.10f, gSize - 0.02f); break;
        case '=':
        case '+': gSize    = fminf(0.60f, gSize + 0.02f); break;
        case 'c': gChroma  = fmaxf(0.0f, gChroma - 0.002f); break;
        case 'C': gChroma  = fminf(0.05f, gChroma + 0.002f); break;
        case 'h': gHighlight = fmaxf(0.0f, gHighlight - 0.1f); break;
        case 'H': gHighlight = fminf(2.0f, gHighlight + 0.1f); break;
        case 'r':
            gSize=0.32f; gRadius=0.22f; gPower=5.0f;
            gRefract=0.18f; gChroma=0.015f; gBlur=3.0f;
            gHighlight=1.0f; gNoise=0.02f;
            break;
        default: return;
    }
}

static void specialKeys(int key, int, int) {
    switch (key) {
        case GLUT_KEY_UP:    gRefract = fminf(0.25f, gRefract + 0.005f); break;
        case GLUT_KEY_DOWN:  gRefract = fmaxf(0.0f,  gRefract - 0.005f); break;
        case GLUT_KEY_LEFT:  gPower   = fmaxf(2.0f,  gPower - 0.5f); break;
        case GLUT_KEY_RIGHT: gPower   = fminf(12.0f, gPower + 0.5f); break;
        default: return;
    }
}

int main(int argc, char* argv[]) {
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA);
    glutInitWindowSize(gWidth, gHeight);
    glutCreateWindow("Liquid Glass - TGA Photo");

    setupRC();

    glutDisplayFunc(renderScene);
    glutReshapeFunc(changeSize);
    glutPassiveMotionFunc(mouseMotion);
    glutMotionFunc(mouseMotion);
    glutKeyboardFunc(keyboard);
    glutSpecialFunc(specialKeys);
    glutIdleFunc(idle);

    printf("=== Liquid Glass — controls ===\n");
    printf("  Mouse        : move the glass plate\n");
    printf("  Arrows L/R   : superellipse power (n)\n");
    printf("  Arrows U/D   : refraction strength\n");
    printf("  [ / ]        : blur radius\n");
    printf("  - / +        : size\n");
    printf("  c / C        : chroma -/+\n");
    printf("  h / H        : highlight -/+\n");
    printf("  1..3         : standard scenes\n");
    printf("  4            : CUSTOM TGA PHOTO SCENE\n");
    printf("  r            : reset\n");
    printf("  Esc          : quit\n");

    glutMainLoop();
    return 0;
}
