#define _CRT_SECURE_NO_WARNINGS   // Visual Studio에서 sprintf 사용 시 나는 C4996 오류를 끈다
/* ============================================================
    총알피하기(닷지) 게임 
    구현 함수 : 구조체, gotoxy, HideCursor, SetColor, SpawnBullets, InBigBullet,
                UpdateBullets, CheckCollision, SpawnBigBullet, UpdateBigBullet,
                InitGame, MovePlayer, ProcessInput, Render, main (main 포함 총 14개)
   ============================================================ */
#include <stdio.h>
#include <stdlib.h>    // srand, system
#include <string.h>    // memset
#include <time.h>      // clock_t, clock, time
#include <windows.h>   // 콘솔 제어, GetAsyncKeyState, Sleep
#include <math.h>      // cos, sin, floor

   /* ============================================================
       상수 정의
      ============================================================ */
#define WIDTH       80    // 게임판 가로 (벽 포함)
#define HEIGHT      40    // 게임판 세로 (벽 포함)
#define MAX_BULLETS 500   // 일반 총알 최대 개수
#define PI          3.14159265358979   // 원주율 (M_PI는 표준이 아니라서 직접 정의)
#define BULLET_STEP 0.4                // 일반 총알의 한 프레임당 이동 거리 (가로 칸 기준, 세로는 ASPECT로 나눔)
#define EDGE_EPS    0.001              // 오른쪽·아래쪽 끝을 벽 칸보다 살짝 안쪽으로 맞출 때 빼는 값
#define ASPECT      2.0                // 글자 한 칸의 세로 길이 ÷ 가로 길이 (세로 1줄 = 가로 2칸)
#define BIG_SIZE    7                  // 큰 총알 크기: 가로 BIG_SIZE*2칸, 세로 BIG_SIZE줄 영역 안의 원
#define BIG_STEP    1.0                // 큰 총알의 한 프레임당 이동 거리 (가로 칸 기준, 화면에서 모든 방향 같은 속도)
#define MAX_BIG     3                  // 동시에 있을 수 있는 큰 총알 최대 개수 (x0.5에서 최대 수명 약 7초 → 5초 주기로 동시에 최대 2개)

/* ------------------------------------------------------------
    색 정의 (글자색 = 빨강 RED, 초록 GREEN, 파랑 BLUE를 | 로 섞어서 만든다)
    - INTENSITY를 더하면 밝은 색이 된다
   ------------------------------------------------------------ */
#define COLOR_DEFAULT (FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE)   // 기본: 흰색(회색빛) - 벽, 글자
#define COLOR_BULLET  (FOREGROUND_RED | FOREGROUND_INTENSITY)                 // 일반 총알: 밝은 빨강
#define COLOR_PLAYER  (FOREGROUND_BLUE | FOREGROUND_INTENSITY)                // 공: 밝은 파랑
#define COLOR_BIG     (FOREGROUND_RED | FOREGROUND_BLUE)                      // 큰 총알: 보라 (빨강 + 파랑, 밝기 없음)

      /* ============================================================
          구조체 정의
         ============================================================ */
         // 플레이어(공): 위치만 가진다
typedef struct {
    int x, y;
} Player;

// 총알: 일반 총알과 큰 총알이 같은 틀을 공유한다
typedef struct {
    double x, y;     // 현재 위치 (큰 총알은 왼쪽 위 모서리)
    double dx, dy;   // 한 프레임당 이동량
    int size;        // 크기 (일반 1, 큰 총알 2 이상)
    int active;      // 화면에 존재하면 1, 아니면 0
} Bullet;

// 게임 전체 상태: 모든 데이터를 하나로 묶는다
typedef struct {
    Player player;
    Bullet bullets[MAX_BULLETS];
    int bulletCount;      // 현재 일반 총알 개수
    Bullet big[MAX_BIG];  // 큰 총알들 (이전 큰 총알이 날아가는 중에도 새 큰 총알을 만들 수 있게 배열로 둔다)
    double speed;         // 총알 속도 배율 (O/P로 조절)
    int gameOver;         // 게임 오버면 1
    clock_t startTime;    // 시작 시각
    clock_t lastSpawn;    // 마지막 총알 추가 시각 (10초 주기)
    clock_t lastBig;      // 마지막 큰 총알 시각 (5초 주기)
    clock_t endTime;      // 게임 오버된 시각 (게임 오버 후 생존 시간을 멈추기 위해)
} Game;

/* ============================================================
    gotoxy 함수
   ============================================================ */

void gotoxy(int x, int y)
{
    COORD pos;      // 콘솔 좌표를 담는 구조체 (X: 가로, Y: 세로)
    HANDLE hOut;    // 콘솔 출력 화면을 가리키는 핸들

    // 음수 좌표는 화면 밖이므로 아무것도 하지 않는다
    if (x < 0 || y < 0) {
        return;
    }

    // COORD의 X, Y는 SHORT형이라 int를 형변환해서 넣는다
    pos.X = (SHORT)x;
    pos.Y = (SHORT)y;

    // 콘솔 출력 핸들을 얻어 커서를 pos 위치로 옮긴다
    hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    SetConsoleCursorPosition(hOut, pos);
}

/* ============================================================
    HideCursor 함수
   ============================================================ */

void HideCursor(void)
{
    CONSOLE_CURSOR_INFO info;   // 커서 정보 (dwSize: 크기, bVisible: 보임 여부)
    HANDLE hOut;                // 콘솔 출력 화면을 가리키는 핸들

    // 현재 콘솔 출력 화면의 핸들을 얻는다
    hOut = GetStdHandle(STD_OUTPUT_HANDLE);

    // 핸들을 얻지 못하면 아무것도 하지 않는다
    if (hOut == INVALID_HANDLE_VALUE || hOut == NULL) {
        return;
    }

    // 1) 현재 커서 정보를 읽어 온다 (실패하면 info가 쓰레기값이므로 중단)
    if (!GetConsoleCursorInfo(hOut, &info)) {
        return;
    }

    // 2) 보임 여부만 FALSE로 바꾼다 (dwSize는 읽어 온 값 그대로)
    info.bVisible = FALSE;

    // 3) 바꾼 정보를 다시 설정한다
    SetConsoleCursorInfo(hOut, &info);
}

/* ============================================================
    SetColor 함수
   ============================================================ */

void SetColor(WORD color)
{
    fflush(stdout);                                                   // 이전 색의 글자를 먼저 화면에 내보낸다
    SetConsoleTextAttribute(GetStdHandle(STD_OUTPUT_HANDLE), color);  // 이후 출력의 색을 바꾼다
}

/* ============================================================
    SpawnBullets 함수
   ============================================================ */
void SpawnBullets(Game* g, int n)
{
    int i, wall, x, y;          // 반복 변수, 고른 벽(0 왼쪽 1 오른쪽 2 위 3 아래), 생성 칸
    double angle;               // 이동 각도
    Bullet* b;                  // 새로 채울 총알의 주소

    if (g == NULL || n <= 0) return;                               // 게임이 없거나 만들 개수가 없음

    for (i = 0; i < n && g->bulletCount < MAX_BULLETS; i++) {      // n을 배개변수로 받아서 n만큼 반복해서 총알을 생성함.
        wall = rand() % 4;                                         // 벽 하나 고르기
        x = (wall == 0) ? 1 : (wall == 1) ? WIDTH - 2 : 1 + rand() % (WIDTH - 2);    // 좌우 벽이면 x 고정
        y = (wall == 2) ? 1 : (wall == 3) ? HEIGHT - 2 : 1 + rand() % (HEIGHT - 2);  // 상하 벽이면 y 고정

        angle = (wall == 0 ? 0.0 : wall == 1 ? 180.0 : wall == 2 ? 90.0 : 270.0)   // 안쪽 수직 방향
            + (double)rand() / RAND_MAX * 120.0 - 60.0;                           // ±60° 랜덤
        angle = angle * PI / 180.0;                                // 도 → 라디안 (cos, sin은 라디안을 받음)

        b = &g->bullets[g->bulletCount++];// g(게임 상태)에서 bulletCount를 불러와서 bullets 배열의 그 번호 칸을 찾고 그 칸의 주소를 b에 저장한 뒤 bulletCount를 1 늘린다.
        b->x = x;                          b->y = y;               // 정수 칸에서 출발
        b->dx = BULLET_STEP * cos(angle);  b->dy = BULLET_STEP / ASPECT * sin(angle);   // 세로는 절반: 화면에서 모든 방향 같은 속도
        b->size = 1;                       b->active = 1;          // 일반 총알, 화면에 존재
    }
}


/* ============================================================
    InBigBullet 함수--------------------12주차-----------------
   ============================================================ */

int InBigBullet(const Bullet* b, int cx, int cy)
{
    int left, top, rx, ry;   // 영역의 왼쪽 위 칸, 영역 안에서의 상대 위치
    double nx, ny;           // 영역 중심 기준 정규화 좌표 (-1 ~ 1)

    if (b == NULL || !b->active || b->size <= 0) return 0;          // 검사할 큰 총알이 없음

    left = (int)floor(b->x);                                         // (int)는 -0.5를 0으로 만들므로 floor 사용
    top = (int)floor(b->y);
    rx = cx - left;                                                  // 영역 안에서 몇 번째 칸인지
    ry = cy - top;
    if (rx < 0 || rx >= b->size * 2 || ry < 0 || ry >= b->size) return 0;   // 영역 밖

    nx = (rx + 0.5 - b->size) / b->size;                             // 가로: 반폭 size칸으로 나눔
    ny = (ry + 0.5 - b->size / 2.0) / (b->size / 2.0);               // 세로: 반높이 size/2줄로 나눔
    return nx * nx + ny * ny <= 1.0;                                 // 원 방정식 안쪽이면 1
}

/* ============================================================
    UpdateBullets 함수-----------------12주차---------------
   ============================================================ */
void UpdateBullets(Game* g)
{
    int i, count;      // 반복 변수, 실제로 처리할 총알 수
    double nx, ny;     // 이동하기 전에 미리 계산한 다음 위치
    Bullet* b;         // 지금 처리하는 총알의 주소

    if (g == NULL || g->bulletCount <= 0) return;                            // 처리할 총알이 없음
    count = (g->bulletCount > MAX_BULLETS) ? MAX_BULLETS : g->bulletCount;   // 배열 밖 접근 방지

    for (i = 0; i < count; i++) {
        b = &g->bullets[i];
        if (!b->active) continue;                                  // 없는 총알은 건너뜀

        nx = b->x + b->dx * g->speed;                              // 1) 다음 위치 미리 계산
        ny = b->y + b->dy * g->speed;
        if (nx < 1.0 || nx >= WIDTH - 1)  b->dx = -b->dx;          // 2) 좌우 벽: dx만 반전
        if (ny < 1.0 || ny >= HEIGHT - 1) b->dy = -b->dy;          //    위아래 벽: dy만 반전

        b->x += b->dx * g->speed;                                  // 3) 바뀐 방향으로 이동
        b->y += b->dy * g->speed;

        if (b->x < 1.0)          b->x = 1.0;                       // 안전장치: 범위 밖이면 안으로 맞춤
        if (b->x >= WIDTH - 1)   b->x = WIDTH - 1 - EDGE_EPS;      //   (오른쪽·아래쪽은 벽 칸이 되지 않게
        if (b->y < 1.0)          b->y = 1.0;                       //    끝보다 조금 작은 값으로)
        if (b->y >= HEIGHT - 1)  b->y = HEIGHT - 1 - EDGE_EPS;
    }
}

/* ============================================================
    CheckCollision 함수
   ============================================================ */

int CheckCollision(const Game* g)
{
    int i, k, count;       // 반복 변수(일반 총알, 큰 총알), 실제로 검사할 일반 총알 수
    int px, py;            // 공의 칸 좌표
    const Bullet* b;       // 지금 검사하는 총알의 주소 (const: 읽기만 함)

    if (g == NULL) return 0;                                                  // 게임이 없으면 충돌도 없음

    px = g->player.x;                                                         // 공의 칸 좌표를 꺼내 둔다
    py = g->player.y;

    // 1) 큰 총알: 원 판정은 InBigBullet에 맡긴다 (비활성이면 0을 반환하므로 따로 검사 안 함)
    for (k = 0; k < MAX_BIG; k++) {
        if (InBigBullet(&g->big[k], px, py)) return 1;
    }

    // 2) 일반 총알: Render와 같이 (int)로 자른 칸이 공의 칸과 같으면 충돌
    count = (g->bulletCount > MAX_BULLETS) ? MAX_BULLETS : g->bulletCount;   // 배열 밖 접근 방지
    for (i = 0; i < count; i++) {                                             // count가 0 이하면 반복하지 않음
        b = &g->bullets[i];
        if (!b->active) continue;                                             // 없는 총알은 건너뜀
        if ((int)b->x == px && (int)b->y == py) return 1;                     // 같은 칸이면 바로 충돌
    }

    return 0;                                                                 // 겹친 총알이 없음
}

/* ============================================================
    SpawnBigBullet 함수
   ============================================================ */

void SpawnBigBullet(Game* g)
{
    int k, wall;           // 큰 총알 자리 번호, 고른 벽 (0 왼쪽, 1 오른쪽, 2 위, 3 아래)
    int s = BIG_SIZE;      // 큰 총알 크기 (영역: 가로 s*2칸, 세로 s줄)
    double vx, vy, len;    // 큰 총알 중심 → 공 중심 벡터, 화면 기준 거리
    Bullet* b;             // 큰 총알의 주소

    if (g == NULL) return;                                 // 게임이 없으면 아무것도 하지 않음(예외상황)
    for (k = 0; k < MAX_BIG - 1 && g->big[k].active; k++); // 빈 자리 찾기 (모두 차 있으면 마지막 자리)
    b = &g->big[k];
    wall = rand() % 4;                                     // 벽 하나 고르기

    // 1) 위치(왼쪽 위 모서리): 고른 벽 바로 바깥에 영역 전체가 숨도록, 벽을 따라서는 랜덤
    b->x = (wall == 0) ? 1 - s * 2 : (wall == 1) ? WIDTH - 1 : 1 + rand() % (WIDTH - 1 - s * 2);
    b->y = (wall == 2) ? 1 - s : (wall == 3) ? HEIGHT - 1 : 1 + rand() % (HEIGHT - 1 - s);

    // 2) 방향: 지금 공의 중심
    vx = (g->player.x + 0.5) - (b->x + s);
    vy = (g->player.y + 0.5) - (b->y + s / 2.0);
    len = sqrt(vx * vx + (vy * ASPECT) * (vy * ASPECT));   // 화면 기준 거리 (세로 1줄 = 가로 2칸, 공은 판 안·총알은 판 밖이라 0이 아님)

    // 3) 이동량: 화면에서 한 프레임에 BIG_STEP만큼, 공 쪽으로 (속도 배율은 UpdateBigBullet이 곱함)
    b->dx = BIG_STEP * vx / len;
    b->dy = BIG_STEP * vy / len;
    b->size = s;
    b->active = 1;
}


/* ============================================================
    UpdateBigBullet 함수
   ============================================================ */

void UpdateBigBullet(Game* g)
{
    Bullet* b;             // 지금 처리하는 큰 총알의 주소
    int k, s, left, top;   // 큰 총알 자리 번호, 크기, 영역의 왼쪽 위 칸

    if (g == NULL) return;                                     // 게임이 없으면 할 일 없음

    for (k = 0; k < MAX_BIG; k++) {
        b = &g->big[k];
        if (!b->active) continue;                              // 없는 큰 총알은 건너뜀
        s = b->size;

        b->x += b->dx * g->speed;                              // 1) 튕기지 않고 직진 (속도 배율을 곱함)
        b->y += b->dy * g->speed;

        left = (int)floor(b->x);                               // 2) 영역의 왼쪽 위 칸 (InBigBullet과 같은 floor 규칙)
        top = (int)floor(b->y);

        // 3) 판 밖으로 완전히 나갔고 멀어지는 중이면 없앤다 (왼쪽, 오른쪽, 위쪽, 아래쪽 순서)
        if ((left + s * 2 - 1 < 1 && b->dx < 0) || (left > WIDTH - 2 && b->dx > 0) ||
            (top + s - 1 < 1 && b->dy < 0) || (top > HEIGHT - 2 && b->dy > 0)) b->active = 0;

        // 안전장치: 크기가 잘못됐거나 판에서 아주 멀리 벗어났으면 없앤다
        if (s <= 0 || b->x < -WIDTH || b->x > WIDTH * 2 || b->y < -HEIGHT || b->y > HEIGHT * 2) b->active = 0;
    }
}

/* ============================================================
    InitGame 함수
   ============================================================ */

void InitGame(Game* g)
{
    clock_t now;    // 현재 시각 (세 타이머에 같은 값을 넣기 위해 한 번만 읽음)

    // 가리키는 게임이 없으면 아무것도 하지 않는다(예외상황을 고려한 안전장치)
    if (g == NULL) {
        return;
    }

    // 1) 구조체 전체를 0으로 비운다
    //    → 모든 일반 총알·큰 총알의 active와 bulletCount가 0이 된다
    memset(g, 0, sizeof(Game));

    // 2) 공을 판의 정중앙에 놓는다
    g->player.x = WIDTH / 2;
    g->player.y = HEIGHT / 2;

    // 3) 속도와 게임 상태를 시작값으로 둔다
    g->speed = 1.0;
    g->gameOver = 0;

    // 4) 세 타이머를 모두 현재 시각으로 맞춘다
    now = clock();
    g->startTime = now;
    g->lastSpawn = now;
    g->lastBig = now;

    // 5) 일반 총알 20개 생성
    SpawnBullets(g, 20);
}

/* ============================================================
    MovePlayer 함수
   ============================================================ */

void MovePlayer(Player* p, int dx, int dy)
{
    int nx, ny;     // 이동한 뒤의 새 위치

    // 움직일 공이 없으면 아무것도 하지 않는다
    if (p == NULL) {
        return;
    }

    // 1) 새 위치를 먼저 계산한다
    nx = p->x + dx;
    ny = p->y + dy;

    // 2) 가로 범위 검사: 벽을 넘으면 벽 바로 앞으로 맞춘다
    if (nx < 1)          nx = 1;            // 왼쪽 벽 앞
    if (nx > WIDTH - 2)  nx = WIDTH - 2;    // 오른쪽 벽 앞

    // 3) 세로 범위 검사: x와 따로 하므로 벽을 따라 미끄러질 수 있다
    if (ny < 1)          ny = 1;            // 위쪽 벽 앞
    if (ny > HEIGHT - 2) ny = HEIGHT - 2;   // 아래쪽 벽 앞

    // 4) 검사를 통과한 위치를 실제 공 위치로 저장한다
    p->x = nx;
    p->y = ny;
}

/* ============================================================
    ProcessInput 함수
   ============================================================ */

int ProcessInput(Game* g)
{
    static int prevR = 0, prevO = 0, prevP = 0;  // 이전 프레임에 눌려 있었는지
    int nowR, nowO, nowP;                         // 이번 프레임에 눌려 있는지
    int dx = 0, dy = 0;                           // 이번 프레임의 공 이동량
    static int vHold = 0;                         // 위/아래 키를 누르고 있는 프레임 수

    if (g == NULL) return 0;                    // 게임 상태가 없으면 게임을 끝낸다(예외상황을 고려한 안전장치)

    if (GetAsyncKeyState(VK_ESCAPE) & 0x8000) return 0;         // ESC는 게임 오버 여부와 상관없이 언제나 종료
    nowR = (GetAsyncKeyState('R') & 0x8000) != 0;           // R, O, P의 현재 눌림 상태를 1 또는 0으로 저장한다
    nowO = (GetAsyncKeyState('O') & 0x8000) != 0;
    nowP = (GetAsyncKeyState('P') & 0x8000) != 0;   

    if (nowR && !prevR) InitGame(g);                    // R: 누르는 순간에만 리셋 (게임 오버 상태에서도 동작)
     // 게임 중일 때만 공 이동과 속도 조절을 받는다
    if (!g->gameOver) {                                 
        if (GetAsyncKeyState('W') & 0x8000) dy -= 1;   // W/A/S/D: 눌린 키의 이동량을 모두 더한다 (W + D → 대각선)
        if (GetAsyncKeyState('S') & 0x8000) dy += 1;  
        if (GetAsyncKeyState('A') & 0x8000) dx -= 1;   
        if (GetAsyncKeyState('D') & 0x8000) dx += 1;   

        // 세로 보정: 세로 1줄은 가로 2칸 길이라서, 누르고 있는 동안 2프레임에 1줄만 움직인다
        if (dy != 0) { if (vHold++ % 2 != 0) dy = 0; }   // 1, 3, 5번째 프레임만 이동 (처음 누르면 바로 이동)
        else vHold = 0;                                    // 손을 떼면 다시 처음부터 센다

        MovePlayer(&g->player, dx, dy);                // 변한 dx,dy값을 통해 MovePlayer의 배개변수로 넣어 통해 실제로 움직이게 한다.

        if (nowO && !prevO && g->speed > 0.5) g->speed -= 0.5;      // O/P: 총아르이 속도를 0.5씩 바꾼다
        if (nowP && !prevP && g->speed < 3.0) g->speed += 0.5;
    }

    prevR = nowR;                       // 이번 프레임의 상태를 다음 프레임의 "이전 상태"로 남긴다  
    prevO = nowO;
    prevP = nowP;
    return 1;   // 게임 계속
}

/* ============================================================
    Render 함수
   ============================================================ */

void Render(const Game* g)
{
    char buf[HEIGHT][WIDTH + 1];   // 판 버퍼 (줄마다 끝에 '\0' 한 칸 추가)
    WORD col[HEIGHT][WIDTH];       // 색 버퍼 (buf와 같은 칸에 그 글자의 색을 저장)
    int start;                     // 같은 색이 이어지는 구간의 시작 칸
    char line[100];                // 상태 줄을 만들어 둘 문자열
    int x, y, i, k, bx, by;        // bx, by: 총알이 그려질 칸, k: 큰 총알 번호
    double sec;                    // 화면에 보여 줄 생존 시간 (초)

    if (g == NULL) return;

    // 1) 벽과 빈칸: 가장자리는 '#', 안쪽은 ' '로 채운다
    for (y = 0; y < HEIGHT; y++) {
        for (x = 0; x < WIDTH; x++) {
            buf[y][x] = (x == 0 || x == WIDTH - 1 || y == 0 || y == HEIGHT - 1) ? '#' : ' ';
            col[y][x] = COLOR_DEFAULT;     // 벽과 빈칸은 기본색
        }
        buf[y][WIDTH] = '\0';      // 한 줄을 문자열로 출력하기 위한 끝 표시
    }

    // 2) 일반 총알: 실수 좌표를 (int)로 잘라 칸을 정한다
    for (i = 0; i < MAX_BULLETS; i++) {
        bx = (int)g->bullets[i].x;
        by = (int)g->bullets[i].y;
        if (g->bullets[i].active && bx >= 1 && bx <= WIDTH - 2 && by >= 1 && by <= HEIGHT - 2) {
            buf[by][bx] = '*';
            col[by][bx] = COLOR_BULLET;    // 빨강
        }
    }

    // 3) 큰 총알: 큰 총알마다 판 안쪽 칸을 InBigBullet으로 원 안인지 확인해 그린다
 //    판 안쪽(x 1 ~ WIDTH-2, y 1 ~ HEIGHT-2)만 검사하므로 벽에 걸치면 안쪽 부분만 보인다 (클리핑)
    for (k = 0; k < MAX_BIG; k++) {
        if (!g->big[k].active) continue;                   // 없는 큰 총알은 건너뜀
        for (by = 1; by <= HEIGHT - 2; by++) {
            for (bx = 1; bx <= WIDTH - 2; bx++) {
                if (InBigBullet(&g->big[k], bx, by)) {
                    buf[by][bx] = '@';
                    col[by][bx] = COLOR_BIG;   // 보라
                }
            }
        }
    }

    // 4) 공: 맨 마지막에 넣어 총알에 가려지지 않게 한다
    buf[g->player.y][g->player.x] = 'O';
    col[g->player.y][g->player.x] = COLOR_PLAYER;   // 파랑

    // 5) 완성된 버퍼를 한 줄씩 출력한다: 같은 색이 이어지는 구간마다 색을 한 번만 바꿔 한꺼번에 찍는다
    for (y = 0; y < HEIGHT; y++) {
        gotoxy(0, y);
        x = 0;
        while (x < WIDTH) {
            start = x;                                            // 구간 시작 칸
            while (x < WIDTH && col[y][x] == col[y][start]) x++;  // 색이 바뀌기 직전까지 전진
            SetColor(col[y][start]);                              // 이 구간의 색으로 바꾸고
            printf("%.*s", x - start, &buf[y][start]);            // start부터 (x - start)글자를 한 번에 출력
        }
    }
    SetColor(COLOR_DEFAULT);       // 아래 상태 줄은 기본색으로

    // 6) 생존 시간: 게임 중이면 지금까지, 게임 오버면 충돌한 순간까지 (게임 오버 후 시간이 멈춘다)
    sec = (double)((g->gameOver ? g->endTime : clock()) - g->startTime) / CLOCKS_PER_SEC;

    // 7) 상태 줄: 문자열로 먼저 만든 뒤 60칸 고정 폭으로 출력한다
    sprintf(line, "총알: %d개  시간: %.1f초  속도: x%.1f", g->bulletCount, sec, g->speed);
    gotoxy(0, HEIGHT);
    printf("%-60s", line);

    // 8) 게임 오버 줄: 최종 생존 시간과 안내를 출력한다. 게임 중이면 공백 60칸으로 덮어 지운다
    if (g->gameOver) sprintf(line, "GAME OVER  생존 시간: %.1f초  R: 다시 시작  ESC: 종료", sec);
    else             line[0] = '\0';
    gotoxy(0, HEIGHT + 1);
    printf("%-60s", line);
}

/* ============================================================
    main 함수
   ============================================================ */

int main(void)
{
    Game game;      // 게임 전체 상태 (전역변수 대신 main의 지역변수)
    CONSOLE_SCREEN_BUFFER_INFO csbi;   // 콘솔 창 정보 (보이는 창의 크기를 확인하기 위해)
    int prevW = 0, prevH = 0;          // 직전 프레임의 창 크기 (처음엔 0 → 첫 프레임에 한 번 화면을 비움)
    int curW, curH;                    // 이번 프레임의 창 크기

    // 1) 준비: 난수 초기화(한 번만), 출력 인코딩, 커서 숨김, 게임 초기화
    srand((unsigned)time(NULL));
#ifndef _MSC_VER
    SetConsoleOutputCP(CP_UTF8);            // gcc(VS Code)로 빌드할 때만: 한글이 깨지지 않게 콘솔 출력을 UTF-8로 설정
#endif                                      // Visual Studio는 한글을 기본 코드페이지(949)로 만들므로 설정하지 않는다
    HideCursor();
    InitGame(&game);

    // 2) 게임 루프: ESC를 누르면 ProcessInput이 0을 반환해 끝난다
    while (ProcessInput(&game)) {
        // 2-1) 갱신과 판정: 게임 오버가 아닐 때만
        if (!game.gameOver) {
            // 마지막 추가 후 10초가 지났으면 일반 총알 10개 추가
            if ((clock() - game.lastSpawn) / CLOCKS_PER_SEC >= 10) {
                SpawnBullets(&game, 10);
                game.lastSpawn = clock();
            }
            // 마지막 큰 총알 후 5초가 지났으면 큰 총알 생성
            if ((clock() - game.lastBig) / CLOCKS_PER_SEC >= 5) {
                SpawnBigBullet(&game);
                game.lastBig = clock();
            }
            UpdateBullets(&game);           // 일반 총알 이동
            UpdateBigBullet(&game);         // 큰 총알 이동
            if (CheckCollision(&game)) {    // 충돌 판정
                game.gameOver = 1;          // 게임 오버로 바꾸고
                game.endTime = clock();     // 그 순간의 시각을 기록한다 (생존 시간 멈춤)
            }
        }

        // 2-2) 잔상 지우기: 창 크기가 바뀌었으면(전체 화면 전환 등) 화면을 한 번 비운다
        GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &csbi);
        curW = csbi.srWindow.Right - csbi.srWindow.Left + 1;    // 지금 보이는 창의 가로 칸 수
        curH = csbi.srWindow.Bottom - csbi.srWindow.Top + 1;    // 지금 보이는 창의 세로 줄 수
        if (curW != prevW || curH != prevH) {
            system("cls");                  // 터미널이 다시 배치하면서 밀려난 예전 글자를 모두 지운다
            HideCursor();                   // cls 뒤에 커서가 다시 보이는 경우를 막는다
            prevW = curW;
            prevH = curH;
        }

        // 2-3) 출력: 게임 오버 여부와 관계없이 매 프레임 그린다
        Render(&game);

        // 2-4) 한 프레임 쉬기 (약 33프레임/초)
        Sleep(30);
    }

    // 3) 종료: 쌓인 키 입력을 비우고, 커서를 판 아래로 옮긴다
    FlushConsoleInputBuffer(GetStdHandle(STD_INPUT_HANDLE));
    gotoxy(0, HEIGHT + 2);
    return 0;
}