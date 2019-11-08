Mathematical Shapes in Model 3D Files
=====================================

These are stored in "SHPE" ([binary](https://gitlab.com/bztsrc/model3d/blob/master/docs/m3d_format.md)) and
"Shape" ([ASCII](https://gitlab.com/bztsrc/model3d/blob/master/docs/a3d_format.md)) chunks. The binary format uses the Id,
and encodes the arguments according to the specified format. The ASCII variant uses the Keyword column, and encodes
material as string, vc_t as a floating point number, and everything else as an integer.

| Id  | Keyword    | Arguments           | Description                                           |
|----:|------------|---------------------|-------------------------------------------------------|
|   0 | "use"      | mi_t                | use material                                          |
|   1 | "inc"      | hi_t vi_t vi_t      | include a shape at position with rotation and scaling |
|   2 | "bone"     | bi_t vi_t vi_t      | include part of the polygon mesh                      |
|   3 | "shpere"   | vi_t vc_t           | shpere(pos, radius)                                   |
|   4 | "cylinder" | vi_t vc_t vi_t vc_t | cylinder(pos1, radius1, pos2, radius2)                |
|   5 | "torus"    | vi_t vi_t vc_t vc_t | torus(pos, ori, radius1, radius2)                     |
|   6 | "cube"     | vi_t vi_t vi_t      | cube(pos1, pos2, pos3) (the bottom 3 points in CCW)   |

The commands can have any combinations of the following arguments:

| Argument   | Description           |
|------------|-----------------------|
| m3dcp_mi_t | material index        |
| m3dcp_hi_t | shape index           |
| m3dcp_bi_t | bone index            |
| m3dcp_vi_t | vertex index          |
| m3dcp_vc_t | floating point scalar |
| m3dcp_i1_t | int8 scalar           |
| m3dcp_i2_t | int16 scalar          |
| m3dcp_i4_t | int32 scalar          |

The available commands are defined in a single static array in [m3d.h](https://gitlab.com/bztsrc/model3d/blob/master/m3d.h),
called `m3d_commandtypes[]`. If you add to this array, no need to change the code, the importer and exporter will support the
new command instantly.

TODO: Bezier, B-Splines, NURBS etc.
