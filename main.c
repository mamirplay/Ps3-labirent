
#include <stdio.h>

char maze[7][11] = {
    "##########",
    "#S.......#",
    "#.####.#.#",
    "#....#.#K#",
    "####.#.#.#",
    "#......DE#",
    "##########"
};

int x = 1, y = 1;
int key = 0;

int main(void) {
    char move;
    int nx, ny;

    printf("LABIRENT - ILK TEST\n");

    while (1) {
        for (int j = 0; j < 7; j++) {
            for (int i = 0; i < 10; i++) {
                putchar(x == i && y == j
                        ? 'P' : maze[j][i]);
            }
            putchar('\n');
        }

        printf("W A S D: ");

        if (scanf(" %c", &move) != 1)
            break;

        nx = x;
        ny = y;

        if (move == 'w') ny--;
        if (move == 's') ny++;
        if (move == 'a') nx--;
        if (move == 'd') nx++;

        if (nx < 0 || nx >= 10 ||
            ny < 0 || ny >= 7)
            continue;

        char tile = maze[ny][nx];

        if (tile == '#') continue;
        if (tile == 'D' && !key) continue;

        x = nx;
        y = ny;

        if (tile == 'K') {
            key = 1;
            printf("Anahtar alindi!\n");
        }

        if (tile == 'E') {
            printf("Kazandiniz!\n");
            break;
        }
    }

    return 0;
}
