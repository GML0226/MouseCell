// Optional build tool for the user-provided AVIF, using libavif.
// From the project root, after building: gcc tools/pack.c -lavif -o build/pack.exe
#include <stdio.h>
#include <avif/avif.h>
#include <math.h>

int main(void) {
    avifDecoder *decoder = avifDecoderCreate();
    avifImage *im = avifImageCreateEmpty();
    if (avifDecoderReadFile(decoder, im, "assets/S9Pro-red.avif") != AVIF_RESULT_OK || !im->alphaPlane)
        return 1;
    avifRGBImage rgb;
    avifRGBImageSetDefaults(&rgb, im);
    rgb.depth = 8;
    rgb.format = AVIF_RGB_FORMAT_BGRA;
    avifRGBImageAllocatePixels(&rgb);
    if (avifImageYUVToRGB(im, &rgb) != AVIF_RESULT_OK)
        return 2;
    printf("Source %ux%u alpha=%u\n", im->width, im->height, im->alphaRowBytes);
    // Area-sample the complete image in premultiplied space, preserving the
    // exact aspect ratio to within a fraction of one destination pixel.
    FILE *file = fopen("assets/S9Pro-red.bgra", "wb");
    if (!file)
        return 3;
    const int width = 122, height = 242;
    double dx = im->width / (double)width, dy = im->height / (double)height;
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++) {
            double c[4] = {0};
            for (int j = (int)(y * dy); j < (y + 1) * dy && j < (int)im->height; j++) {
                double vertical = fmin(j + 1, (y + 1) * dy) - fmax(j, y * dy);
                for (int i = (int)(x * dx); i < (x + 1) * dx && i < (int)im->width; i++) {
                    double area = vertical * (fmin(i + 1, (x + 1) * dx) - fmax(i, x * dx));
                    const uint8_t *p = rgb.pixels + j * rgb.rowBytes + 4 * i;
                    c[3] += area * p[3];
                    for (int k = 0; k < 3; k++)
                        c[k] += area * p[k] * p[3] / 255.;
                }
            }
            for (int k = 0; k < 4; k++)
                fputc((int)(c[k] / (dx * dy) + .5), file);
        }
    avifRGBImageFreePixels(&rgb);
    avifImageDestroy(im);
    avifDecoderDestroy(decoder);
    return fclose(file);
}
