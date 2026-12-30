#ifndef THD_RASTER_H
#define THD_RASTER_H
#include "su27.h"

enum { THD_BANDS = (FLIGHT_HEIGHT + FLIGHT_ROWS - 1) / FLIGHT_ROWS,
       THD_RAMP = 32 };

typedef struct {
    int16_t x, y;                    /* screen coordinates in eighths of a pixel */
    uint16_t z, light;               /* reciprocal depth, material ramp index */
} thd_projected_vertex_t;

/* Direct references allow the same mesh to include independently hinged
 * triangles. Bias is in reciprocal Z units for coplanar paint only. */
typedef struct { uint16_t i0, i1, i2; uint8_t material, bias; } tri_t;

typedef struct {
    const thd_projected_vertex_t *v;
    const tri_t *tri;
    const uint16_t (*palette)[THD_RAMP];
    uint16_t *indices;
    uint16_t *ranges;               /* half-screen mask and [first,last+1] */
    uint16_t face_count, capacity;
    uint16_t start[THD_BANDS + 1];
    bool overflow;
} thd_mesh_t;

typedef struct {
    uint16_t *rgb, *z;
    int x, y, w, h, stride;          /* stride in pixels, packed Z */
} thd_tile_t;

/* Each tile belongs to a single horizontal band. */
void thd_prepare_bands(thd_mesh_t *mesh);
void thd_draw_band(const thd_mesh_t *mesh, const thd_tile_t *tile, const thd_tile_t *second);
#endif
