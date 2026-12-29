/*
    Name:            mandelbrot.c
    Description:     Mandelbrot set generation code
    Author:          Cesare Guardino
    First version:   May 16 2018
*/

#include <ctype.h>      /* toupper */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>     /* atoi */
#include <string.h>     /* strlen */
#include "data_types.h"

#ifdef REAL_QUAD
    #include <quadmath.h>
#endif

#define CONTOUR_LEVELS 64
#define COLOR_THEME "cosmic"
#define MAX_ITERATIONS 2048
#define MAX_PIXELS 1024
#define FRACTAL_TYPE 1
#ifdef REAL_QUAD
    #define PERTURBATION 1
#else
    #define PERTURBATION 0
#endif

struct cpoint {
    REAL x0, y0;
    unsigned int iter;
};

struct cregion {
    struct cpoint A, B;
};

struct sregion {
    unsigned int nPx, nPy;
};

struct cpoint *scanPoints(const struct cregion domain, const struct sregion screen, unsigned int maxIterations, const struct cpoint C, const bool isJulia, const bool usePerturbation);
FILE *outputPoints(char *fileName, const struct cpoint *cpoints, const struct cregion domain, const struct sregion screen, unsigned int contourLevels);
FILE *printPointsInSet(char *fileName, const struct cpoint *cpoints, const struct sregion screen, unsigned int maxIterations, char symbol);
FILE *createGnuplotScipt(char *fileName, char *pngFile, char *csvFile, unsigned int contourLevels, unsigned int width, unsigned int height, const char *paletteFormula);
const char *getRGBFormula(const char *colorTheme);

int main(int argc, char *argv[])
{
    unsigned int maxPixels = MAX_PIXELS;
    unsigned int contourLevels = CONTOUR_LEVELS;
    const char *colorTheme = COLOR_THEME;
    const char *paletteFormula;
    unsigned int maxIterations = MAX_ITERATIONS;
    unsigned int fractalType = FRACTAL_TYPE;
    unsigned int perturbation = PERTURBATION;
    char outputPrefix[256] = "contours";
    char csvFile[264];
    char plotFile[264];
    char pngFile[264];
    char textFile[264];
    unsigned int nPx;
    unsigned int nPy;
    REAL xMin = -2.5, xMax = 1.0, yMin = -1.3, yMax = 1.3;
    REAL xC = 0.0, yC = 0.0;

    int argIndex = 1;
    int positionalCount;
    while (argIndex < argc)
    {
        const char *option = argv[argIndex];
        const char *value;
        if (strcmp(option, "--") == 0) {
            argIndex++;
            break;
        }
        if (option[0] != '-' || !isalpha((unsigned char)option[1])) {
            break;
        }
        argIndex++;

        if (argIndex >= argc) {
            fprintf(stderr, "mandelbrot: missing value for option %s\n", option);
            return 1;
        }
        value = argv[argIndex++];

        if (strcmp(option, "-c") == 0) {
            contourLevels = atoi(value);
        } else if (strcmp(option, "-f") == 0) {
            fractalType = atoi(value);
        } else if (strcmp(option, "-i") == 0) {
            maxIterations = atoi(value);
        } else if (strcmp(option, "-p") == 0) {
            perturbation = atoi(value);
        } else if (strcmp(option, "-s") == 0) {
            maxPixels = atoi(value);
        } else if (strcmp(option, "-t") == 0) {
            colorTheme = value;
        } else if (strcmp(option, "-o") == 0) {
            if (strlen(value) >= sizeof(outputPrefix)) {
                fprintf(stderr, "mandelbrot: output prefix is too long\n");
                return 1;
            }
            strcpy(outputPrefix, value);
        } else {
            fprintf(stderr, "mandelbrot: illegal option %s\n", option);
            return 1;
        }
    }

    positionalCount = argc - argIndex;
    if (positionalCount < 4) {
        printf("Usage: mandelbrot [-c contours] [-f fractal] [-i iterations] [-p perturbation] [-s size] [-t theme-name] [-o output-prefix] x_min x_max y_min y_max [x_j y_j]\n");
        printf("    x_j and y_j specify the Julia parameter and default to 0.0 when omitted.\n");
        printf("    -p 1 uses perturbation, -p 0 does not. Default for this build: %d.\n", PERTURBATION);
        printf("    -t accepts bubblegum, candy, cosmic, fire, floral, hot, imperial, ocean, rainbow, volcano, or text.\n");
        printf("Examples:\n");
        printf("    Mandelbrot Set: mandelbrot -c 64 -f 1 -i 2048 -s 1024 -t cosmic -2.5 1.0 -1.3 1.3 0.0 0.0\n");
        printf("    Julia Set:      mandelbrot -c 64 -f 2 -i 2048 -s 1024 -t cosmic -1.5 1.5 -1.5 1.5 0.45 0.1428\n");
        return 1;
    }

    paletteFormula = getRGBFormula(colorTheme);
    if (paletteFormula == NULL && strcmp(colorTheme, "text") != 0) {
        fprintf(stderr, "mandelbrot: unknown color theme '%s'\n", colorTheme);
        return 1;
    }

    #ifdef REAL_QUAD
        xMin = strtoflt128(argv[argIndex++], NULL);
        xMax = strtoflt128(argv[argIndex++], NULL);
        yMin = strtoflt128(argv[argIndex++], NULL);
        yMax = strtoflt128(argv[argIndex++], NULL);
    #else
        #ifdef REAL_LONG
            xMin = strtold(argv[argIndex++], NULL);
            xMax = strtold(argv[argIndex++], NULL);
            yMin = strtold(argv[argIndex++], NULL);
            yMax = strtold(argv[argIndex++], NULL);
        #else
            xMin = atof(argv[argIndex++]);
            xMax = atof(argv[argIndex++]);
            yMin = atof(argv[argIndex++]);
            yMax = atof(argv[argIndex++]);
        #endif  // REAL_LONG
    #endif  // REAL_QUAD

    if (positionalCount == 6 && fractalType == 2)
    {
        #ifdef REAL_QUAD
            xC = strtoflt128(argv[argIndex++], NULL);
            yC = strtoflt128(argv[argIndex++], NULL);
        #else
            #ifdef REAL_LONG
                xC = strtold(argv[argIndex++], NULL);
                yC = strtold(argv[argIndex++], NULL);
            #else
                xC = atof(argv[argIndex++]);
                yC = atof(argv[argIndex++]);
            #endif  // REAL_LONG
        #endif  // REAL_QUAD
    }

    for (const char *p = outputPrefix; *p; p++) {
        if (!isalnum((unsigned char)*p) && *p != '-' && *p != '_' && *p != '.') {
            fprintf(stderr, "mandelbrot: output prefix contains an invalid character\n");
            return 1;
        }
    }

    snprintf(csvFile, sizeof(csvFile), "%s.csv", outputPrefix);
    snprintf(plotFile, sizeof(plotFile), "%s.plt", outputPrefix);
    snprintf(pngFile, sizeof(pngFile), "%s.png", outputPrefix);
    if (strcmp(outputPrefix, "contours") == 0) {
        strcpy(textFile, "mandelbrot.txt");
    } else {
        snprintf(textFile, sizeof(textFile), "%s.txt", outputPrefix);
    }

    if (yMax - yMin > xMax - xMin)
    {
        nPx = (xMax - xMin) * maxPixels / (yMax - yMin);
        nPy = maxPixels;
    }
    else
    {
        nPx = maxPixels;
        nPy = (yMax - yMin) * maxPixels / (xMax - xMin);
    }

    struct cpoint A = { xMin, yMin, 0 };
    struct cpoint B = { xMax, yMax, 0 };
    struct cpoint C = { xC, yC, 0 };
    struct cregion domain = { A, B };
    struct sregion screen = { nPx, nPy };

    struct cpoint *cpoints = scanPoints(domain, screen, maxIterations, C, fractalType == 2, perturbation != 0);

    remove(csvFile);
    remove(plotFile);
    remove(pngFile);
    remove(textFile);

    if (cpoints == NULL) {
        printf("mandelbrot: error in calculating points");
        return 2;
    }

    outputPoints(csvFile, cpoints, domain, screen, contourLevels);
    if (strcmp(colorTheme, "text") == 0) {
        printPointsInSet(textFile, cpoints, screen, maxIterations, '*');
    }

    free(cpoints);

    if (paletteFormula != NULL && createGnuplotScipt(plotFile, pngFile, csvFile, contourLevels, nPx, nPy, paletteFormula) != NULL)
    {
        char command[300];
        snprintf(command, sizeof(command), "gnuplot < %s", plotFile);
        if (system(command) != 0) {
            fprintf(stderr, "mandelbrot: gnuplot failed\n");
            return 3;
        }
        //system("ps2pdf contours.ps");
        //system("contours.pdf");
    }
}

/* Perturbation: reference orbits are iterated in REAL precision, and each pixel
   iterates only its small difference from a reference in double precision. */
struct orbit {
    double *x, *y;
    unsigned int len;
};

/* Orbit of (x, y) under z -> z^2 + c, stored until it escapes (at least 2 points). */
static struct orbit referenceOrbit(REAL x, REAL y, const REAL cx, const REAL cy, unsigned int maxIterations)
{
    size_t size = (size_t)maxIterations + 2;
    struct orbit o = { malloc(size * sizeof(double)), malloc(size * sizeof(double)), 0 };
    if (o.x == NULL || o.y == NULL) {
        fprintf(stderr, "mandelbrot: out of memory\n");
        exit(2);
    }

    while (o.len < size) {
        o.x[o.len] = (double)x;
        o.y[o.len] = (double)y;
        o.len++;
        if (o.len >= 2 && x*x + y*y >= 4) {
            break;
        }
        REAL xTemp = x*x - y*y + cx;
        y = 2*x*y + cy;
        x = xTemp;
    }

    return o;
}

/* (dx, dy) is the pixel's initial offset from ref, (dcx, dcy) its offset in c.
   "critical" is the reference starting at z = 0, used for rebasing. */
static unsigned int perturbedIterations(const struct orbit *ref, const struct orbit *critical,
                                        double dx, double dy, const double dcx, const double dcy,
                                        unsigned int maxIterations)
{
    unsigned int m = 0;
    unsigned int iteration = 0;
    double x = ref->x[0] + dx;
    double y = ref->y[0] + dy;

    while (x*x + y*y < 4 && iteration < maxIterations)
    {
        const double X = ref->x[m], Y = ref->y[m];
        const double dxTemp = 2*(X*dx - Y*dy) + dx*dx - dy*dy + dcx;
        dy = 2*(X*dy + Y*dx) + 2*dx*dy + dcy;
        dx = dxTemp;
        m++;
        iteration++;

        x = ref->x[m] + dx;
        y = ref->y[m] + dy;

        /* Rebase to avoid glitches, or when the reference runs out */
        if (x*x + y*y < dx*dx + dy*dy || m == ref->len - 1) {
            ref = critical;
            m = 0;
            dx = x;
            dy = y;
        }
    }

    return iteration;
}
struct cpoint *scanPoints(const struct cregion domain, const struct sregion screen, unsigned int maxIterations, const struct cpoint C, const bool isJulia, const bool usePerturbation)
{
    struct cpoint *cpoints = malloc(screen.nPx * screen.nPy * sizeof(struct cpoint));

    REAL deltaX = (domain.B.x0 - domain.A.x0) / screen.nPx;
    REAL deltaY = (domain.B.y0 - domain.A.y0) / screen.nPy;

    // Reference orbit at the centre of the image:
    const REAL xRef = (domain.A.x0 + domain.B.x0) / 2;
    const REAL yRef = (domain.A.y0 + domain.B.y0) / 2;
    struct orbit ref = { NULL, NULL, 0 };
    struct orbit critical = { NULL, NULL, 0 };
    if (usePerturbation) {
        ref = isJulia ? referenceOrbit(xRef, yRef, C.x0, C.y0, maxIterations)
                      : referenceOrbit(0, 0, xRef, yRef, maxIterations);
        critical = isJulia ? referenceOrbit(0, 0, C.x0, C.y0, maxIterations) : ref;
    }

    // Loop over all screen pixels:
    struct cpoint *ptr = cpoints;
    for (int j = 0; j < screen.nPy; j++)
    {
        for (int i = 0; i < screen.nPx; i++)
        {
            // Determine sample point in complex plane by scaling current pixel coordinates:
            const REAL x0 = domain.A.x0 + deltaX*i;
            const REAL y0 = domain.A.y0 + deltaY*j;

            unsigned int iteration = 0;
            if (usePerturbation)
            {
                // Offsets are taken in REAL precision, then converted to double:
                const double offX = (double)(x0 - xRef);
                const double offY = (double)(y0 - yRef);
                iteration = perturbedIterations(&ref, &critical,
                    isJulia ? offX : 0.0, isJulia ? offY : 0.0,
                    isJulia ? 0.0 : offX, isJulia ? 0.0 : offY,
                    maxIterations);
            }
            else
            {
                // Set point C: For Mandelbot sets this is the current sample point. For Julia sets this is contant and pre-defined:
                const REAL xC = isJulia ? C.x0 : x0;
                const REAL yC = isJulia ? C.y0 : y0;

                // Set initial values: For Mandelbot sets this 0. For Julia sets this is the current sample point:
                REAL x = isJulia ? x0 : 0.0;
                REAL y = isJulia ? y0 : 0.0;

                while (x*x + y*y < 4 && iteration < maxIterations)
                {
                    REAL xTemp = x*x - y*y + xC;
                    y = 2*x*y + yC;
                    x = xTemp;
                    iteration++;
                }
            }

            struct cpoint p = { x0, y0, iteration };
            *ptr++ = p;
        }
    }

    if (isJulia) {
        free(critical.x);
        free(critical.y);
    }
    free(ref.x);
    free(ref.y);

    return cpoints;
}

FILE *outputPoints(char *fileName, const struct cpoint *cpoints, const struct cregion domain, const struct sregion screen, unsigned int contourLevels)
{
    FILE *fp;
    if ((fp = fopen(fileName, "w")) == NULL) {
        printf("mandelbrot: can't open %s\n", fileName);
        return NULL;
    }

    REAL factor = 1.0 / (domain.B.x0 - domain.A.x0);

    #ifdef REAL_QUAD
        int prec = 34;
        unsigned int n = 128;
        char x_str[n];
        char y_str[n];
    #endif

    for (int j = 0; j < screen.nPy; j++)
    {
        for (int i = 0; i < screen.nPx; i++)
        {
            #ifdef REAL_QUAD
                quadmath_snprintf(x_str, n + 1, "%36.*Qf", prec, (cpoints->x0 - domain.A.x0) * factor);
                quadmath_snprintf(y_str, n + 1, "%36.*Qf", prec, (cpoints->y0 - domain.A.y0) * factor);
                fprintf(fp, "%s, %s, %d\n", x_str, y_str, (cpoints->iter)%contourLevels);
            #else
                #ifdef REAL_LONG
                    fprintf(fp, "%.21Lf, %.21Lf, %d\n", (cpoints->x0 - domain.A.x0) * factor, (cpoints->y0 - domain.A.y0) * factor, (cpoints->iter)%contourLevels);
                #else
                    fprintf(fp, "%.17g, %.17g, %d\n", cpoints->x0, cpoints->y0, (cpoints->iter)%contourLevels);
                #endif  // REAL_LONG
            #endif  // REAL_QUAD

            cpoints++;
        }

        fprintf(fp, "\n");
    }

    fclose(fp);
}

FILE *printPointsInSet(char *fileName, const struct cpoint *cpoints, const struct sregion screen, unsigned int maxIterations, char symbol)
{
    FILE *fp;
    if ((fp = fopen(fileName, "w")) == NULL) {
        printf("mandelbrot: can't open %s\n", fileName);
        return NULL;
    }

    for (int j = 0; j < screen.nPy; j++)
    {
        for (int i = 0; i < screen.nPx; i++)
        {
            fprintf(fp, "%c", (cpoints->iter) == maxIterations ? symbol : ' ');
            cpoints++;
        }

        fprintf(fp, "\n");
    }

    fclose(fp);
}

FILE *createGnuplotScipt(char *fileName, char *pngFile, char *csvFile, unsigned int contourLevels, unsigned int width, unsigned int height, const char *paletteFormula)
{
    FILE *fp;
    if ((fp = fopen(fileName, "w")) == NULL) {
        printf("mandelbrot: can't open %s\n", fileName);
        return NULL;
    }

    fprintf(fp, "reset\n");
    fprintf(fp, "\n");
    fprintf(fp, "unset key\n");
    fprintf(fp, "unset grid\n");
    fprintf(fp, "unset xzeroaxis\n");
    fprintf(fp, "unset yzeroaxis\n");
    fprintf(fp, "unset xtics\n");
    fprintf(fp, "unset ytics\n");
    fprintf(fp, "unset border\n");
    fprintf(fp, "unset surface\n");
    fprintf(fp, "unset colorbox\n");
    fprintf(fp, "\n");
    fprintf(fp, "set contour base\n");
    fprintf(fp, "set view map\n");
    fprintf(fp, "set cntrparam levels %d\n", contourLevels);
    fprintf(fp, "set palette rgbformulae %s\n", paletteFormula);
    fprintf(fp, "\n");
    fprintf(fp, "set size ratio -1\n");
    fprintf(fp, "set lmargin at screen 0\n");
    fprintf(fp, "set rmargin at screen 1\n");
    fprintf(fp, "set tmargin at screen 0\n");
    fprintf(fp, "set bmargin at screen 1\n");
    fprintf(fp, "set terminal png size %d,%d\n", width, height);
    fprintf(fp, "set output '%s'\n", pngFile);
    fprintf(fp, "splot '%s' u 1:2:3 w image\n", csvFile);
    fclose(fp);

    return fp;
}

const char *getRGBFormula(const char *colorTheme)
{
    if (strcmp(colorTheme, "bubblegum") == 0) return "21,23,3";
    if (strcmp(colorTheme, "candy") == 0) return "3,26,3";
    if (strcmp(colorTheme, "cosmic") == 0) return "30,31,32";
    if (strcmp(colorTheme, "fire") == 0) return "21,22,23";
    if (strcmp(colorTheme, "floral") == 0) return "3,13,17";
    if (strcmp(colorTheme, "hot") == 0) return "34,35,36";
    if (strcmp(colorTheme, "imperial") == 0) return "3,23,21";
    if (strcmp(colorTheme, "ocean") == 0) return "23,26,3";
    if (strcmp(colorTheme, "rainbow") == 0) return "22,13,15";
    if (strcmp(colorTheme, "volcano") == 0) return "7,5,15";
    return NULL;
}
