#include "y2program.h"
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define SEGMENTS 12
#define RINGS 3
#define MAX_TARGETS (SEGMENTS * RINGS)
#define CX 240.0f
#define CY 192.0f
#define R_NEAR 154.0f
#define R_FAR 34.0f

typedef struct {
    int seg;
    float z;
    bool alive;
    uint32_t color;
} Target;

typedef struct {
    float angle;
    float z;
    float vz;
    float va;
} Ball;

static Target targets[MAX_TARGETS];
static Ball ball;
static float paddle_angle = (float)(M_PI * 1.5);
static int score = 0;
static int highscore = 0;
static int lives = 3;
static int level = 1;
static bool paused = false;
static bool game_over = false;
static bool level_clear = false;

static void draw_centered_text(y2_program *p, int y, const char *text, uint32_t color, y2_size size) {
    int w = y2_text_width(text, size);
    int x = (480 - w) / 2;
    if (x < 4) x = 4;
    y2_text_sized(p, x, y, text, color, size);
}

static void load_highscore(y2_program *p) {
    size_t sz = 0;
    char *data = y2_load(p, "highscore.txt", &sz);
    if (data) {
        highscore = atoi(data);
        free(data);
    }
}

static void save_highscore(y2_program *p) {
    if (score > highscore) highscore = score;
    char buf[32];
    int len = snprintf(buf, sizeof(buf), "%d", highscore);
    if (len > 0) y2_save(p, "highscore.txt", buf, (size_t)len);
}

static int count_remaining_targets(void) {
    int count = 0;
    for (int i = 0; i < MAX_TARGETS; i++) {
        if (targets[i].alive) count++;
    }
    return count;
}

static void init_level(void) {
    static const uint32_t ring_colors[RINGS] = { 0xEF4444, 0x38BDF8, 0x22C55E };
    int idx = 0;
    for (int r = 0; r < RINGS; r++) {
        for (int s = 0; s < SEGMENTS; s++) {
            targets[idx].seg = s;
            targets[idx].z = 0.68f + r * 0.095f;
            if (level == 1) {
                targets[idx].alive = (r == 0 && s % 2 == 0) || (r == 1 && s % 2 == 1);
            } else if (level == 2) {
                targets[idx].alive = ((s + r) % 2 == 0);
            } else {
                targets[idx].alive = true;
            }
            targets[idx].color = ring_colors[r];
            idx++;
        }
    }
}

static void reset_ball(void) {
    ball.angle = paddle_angle;
    ball.z = 0.14f;
    ball.vz = 0.48f + (level - 1) * 0.04f;
    ball.va = 0.95f;
}

static void reset_game(void) {
    score = 0;
    lives = 3;
    level = 1;
    game_over = false;
    level_clear = false;
    paused = false;
    init_level();
    reset_ball();
}

static void project(float angle, float z, float *ox, float *oy) {
    float r = R_NEAR * (1.0f - z) + R_FAR * z;
    *ox = CX + cosf(angle) * r;
    *oy = CY + sinf(angle) * r;
}

static float wrap_angle(float a) {
    const float two_pi = (float)(2.0 * M_PI);
    while (a < 0.0f) a += two_pi;
    while (a >= two_pi) a -= two_pi;
    return a;
}

static float angle_diff(float a, float b) {
    return atan2f(sinf(a - b), cosf(a - b));
}

static void update_game(y2_program *p, float dt) {
    if (paused || game_over || level_clear) return;

    ball.z += ball.vz * dt;
    ball.angle = wrap_angle(ball.angle + ball.va * dt);

    if (ball.z >= 0.98f) {
        ball.z = 0.98f;
        ball.vz = -fabsf(ball.vz);
    }

    float seg_angle = (float)(2.0 * M_PI) / SEGMENTS;
    int ball_seg = (int)(ball.angle / seg_angle) % SEGMENTS;

    for (int i = 0; i < MAX_TARGETS; i++) {
        if (!targets[i].alive) continue;
        if (targets[i].seg == ball_seg && fabsf(ball.z - targets[i].z) < 0.042f) {
            targets[i].alive = false;
            ball.vz = -ball.vz;
            score += 100;
            if (score > highscore) highscore = score;
            break;
        }
    }

    if (count_remaining_targets() == 0) {
        level_clear = true;
        save_highscore(p);
        return;
    }

    if (ball.z <= 0.07f) {
        float diff = angle_diff(ball.angle, paddle_angle);
        if (fabsf(diff) <= 0.48f) {
            ball.z = 0.07f;
            ball.vz = fabsf(ball.vz);
            ball.va += diff * 2.2f;
            if (ball.va > 3.0f) ball.va = 3.0f;
            if (ball.va < -3.0f) ball.va = -3.0f;
        } else if (ball.z <= 0.0f) {
            lives--;
            if (lives <= 0) {
                lives = 0;
                game_over = true;
                save_highscore(p);
            } else {
                reset_ball();
            }
        }
    }
}

static void draw_bottle(y2_program *p, int seg, float z, uint32_t color) {
    float seg_angle = (float)(2.0 * M_PI) / SEGMENTS;
    float mid_a = (seg + 0.5f) * seg_angle;
    float bx, by;
    project(mid_a, z, &bx, &by);

    float scale = 1.0f - z * 0.65f;
    float dx = cosf(mid_a), dy = sinf(mid_a);
    float px = -dy, py = dx;

    float half_w = 8.5f * scale;
    float body_len = 11.0f * scale;
    float neck_len = 5.0f * scale;

    y2_line(p,
            bx - px * half_w, by - py * half_w,
            bx + px * half_w, by + py * half_w,
            body_len, color);

    y2_line(p,
            bx - dx * (body_len * 0.42f), by - dy * (body_len * 0.42f),
            bx - dx * (body_len * 0.42f + neck_len), by - dy * (body_len * 0.42f + neck_len),
            4.2f * scale, 0xE2E8F0);
}

static void draw_frame(y2_program *p) {
    y2_fill(p, 0, 0, 480, 360, 0x040A14);

    /* Obere Y2 Statusleiste */
    y2_fill(p, 0, 0, 480, 26, 0x0F2544);
    y2_fill(p, 0, 25, 480, 1, 0x1E3A5F);

    char hud[96];
    snprintf(hud, sizeof(hud), "TUBE BREAKER  LVL %d  PTS %d  HI %d", level, score, highscore);
    y2_text_sized(p, 8, 5, hud, 0x38BDF8, Y2_SMALL);

    char balls_txt[24];
    snprintf(balls_txt, sizeof(balls_txt), "BALLS:%d", lives);
    int bw = y2_text_width(balls_txt, Y2_SMALL);
    y2_text_sized(p, 472 - bw, 5, balls_txt, 0xF0F4F8, Y2_SMALL);

    /* 3D-Tunnel-Linien */
    for (int s = 0; s < SEGMENTS; s++) {
        float a = (float)s * (float)(2.0 * M_PI) / SEGMENTS;
        float x0, y0, x1, y1;
        project(a, 0.0f, &x0, &y0);
        project(a, 1.0f, &x1, &y1);
        y2_line(p, x0, y0, x1, y1, 1.0f, 0x162A4C);
    }

    const float rings_z[5] = { 0.0f, 0.25f, 0.50f, 0.75f, 1.0f };
    for (int r = 0; r < 5; r++) {
        float rad = R_NEAR * (1.0f - rings_z[r]) + R_FAR * rings_z[r];
        y2_ring(p, CX, CY, rad, 1.0f, 0x1E3A5F);
    }

    /* Flaschen in der Tiefe */
    for (int i = 0; i < MAX_TARGETS; i++) {
        if (targets[i].alive) {
            draw_bottle(p, targets[i].seg, targets[i].z, targets[i].color);
        }
    }

    /* Rotes Click-Wheel-Paddle */
    const int arc_steps = 8;
    float arc_half = 0.42f;
    for (int i = 0; i < arc_steps; i++) {
        float a0 = paddle_angle - arc_half + (2.0f * arc_half * i) / arc_steps;
        float a1 = paddle_angle - arc_half + (2.0f * arc_half * (i + 1)) / arc_steps;
        float x0 = CX + cosf(a0) * (R_NEAR - 4.0f);
        float y0 = CY + sinf(a0) * (R_NEAR - 4.0f);
        float x1 = CX + cosf(a1) * (R_NEAR - 4.0f);
        float y1 = CY + sinf(a1) * (R_NEAR - 4.0f);
        y2_line(p, x0, y0, x1, y1, 11.0f, 0xEF4444);
    }

    /* 3D-Ball */
    float bx, by;
    project(ball.angle, ball.z, &bx, &by);
    float br = 10.5f * (1.0f - ball.z * 0.65f);
    if (br < 3.5f) br = 3.5f;
    y2_disc(p, bx, by, br, 0xFFFFFF);

    /* Pixelgenau zentrierte Overlays für Game Over, Level Clear & Pause */
    if (game_over || level_clear || paused) {
        y2_shade(p, 40, 128, 400, 122, 0xE60A192F);
        y2_line(p, 40, 128, 440, 128, 2.0f, 0x38BDF8);
        y2_line(p, 40, 250, 440, 250, 2.0f, 0x38BDF8);

        if (game_over) {
            draw_centered_text(p, 146, "GAME OVER", 0xEF4444, Y2_LARGE);
            draw_centered_text(p, 206, "Press Select to restart", 0xF0F4F8, Y2_SMALL);
        } else if (level_clear) {
            char msg[32];
            snprintf(msg, sizeof(msg), "LEVEL %d CLEAR!", level);
            draw_centered_text(p, 146, msg, 0x22C55E, Y2_LARGE);
            draw_centered_text(p, 206, "Press Select for next level", 0xF0F4F8, Y2_SMALL);
        } else {
            draw_centered_text(p, 146, "PAUSED", 0x38BDF8, Y2_LARGE);
            draw_centered_text(p, 206, "Press Select to resume", 0xF0F4F8, Y2_SMALL);
        }
    }

    y2_present(p);
}

int main(void) {
    y2_program *p = y2_open();
    if (!p) return 1;

    load_highscore(p);
    reset_game();
    draw_frame(p);

    int64_t last_ms = y2_ms();

    for (;;) {
        y2_event e = y2_wait(p, y2_lit(p) ? 16 : -1);
        if (e.kind == Y2_END) break;

        if (e.kind == Y2_PRESSED) {
            if (e.button == Y2_BACK) {
                break;
            } else if (e.button == Y2_WHEEL_ON || e.button == Y2_NEXT) {
                paddle_angle = wrap_angle(paddle_angle + 0.19f);
            } else if (e.button == Y2_WHEEL_BACK || e.button == Y2_PREVIOUS) {
                paddle_angle = wrap_angle(paddle_angle - 0.19f);
            } else if (e.button == Y2_SELECT || e.button == Y2_PLAY) {
                if (game_over) {
                    reset_game();
                } else if (level_clear) {
                    level++;
                    level_clear = false;
                    init_level();
                    reset_ball();
                } else {
                    paused = !paused;
                }
            }
        }

        if (e.kind == Y2_NOTHING || e.kind == Y2_REDRAW) {
            int64_t now = y2_ms();
            float dt = (float)(now - last_ms) / 1000.0f;
            if (dt > 0.05f) dt = 0.05f;
            last_ms = now;

            if (y2_lit(p)) {
                update_game(p, dt);
                draw_frame(p);
            }
        }
    }

    save_highscore(p);
    y2_close(p);
    return 0;
}
