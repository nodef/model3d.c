Mathematical Shapes in Model 3D Files
=====================================

These are stored in "SHPE" ([binary](https://gitlab.com/bztsrc/model3d/blob/master/docs/m3d_format.md)) and
"Shape" ([ASCII](https://gitlab.com/bztsrc/model3d/blob/master/docs/a3d_format.md)) chunks. The binary format uses the Id,
and encodes the arguments according to the specified format. The ASCII variant uses the Keyword column, and encodes
material as string, vc_t as a floating point number, and everything else as an integer.

Command Arguments
-----------------

The commands can have any combinations of the following arguments (with one exception, `m3dcp_mi_t` must be alone):

| Argument   | Description           |
|------------|-----------------------|
| m3dcp_mi_t | material index        |
| m3dcp_hi_t | shape index           |
| m3dcp_bi_t | bone index            |
| m3dcp_ti_t | texture map index     |
| m3dcp_vi_t | vertex index          |
| m3dcp_vc_t | floating point scalar |
| m3dcp_i1_t | int8 scalar           |
| m3dcp_i2_t | int16 scalar          |
| m3dcp_i4_t | int32 scalar          |
| m3dcp_va_t | variable argument     |

The available commands are defined in a single static array in [m3d.h](https://gitlab.com/bztsrc/model3d/blob/master/m3d.h),
called `m3d_commandtypes[]`. If you add to this array, no need to change the code, the importer and exporter will support the
new command instantly.

Variodic argument `m3dcp_va_t` is special, it can occour only once in an argument list, and it can't be the last. It encodes
an integer number, the number of how many times the remaining arguments are repeated. For example
```
m3dcp_bi_t, m3dcp_va_t, m3dcp_vi_t = means the command has a bone index argument, then n times a vertex index.
10, 3, 20, 21, 23
m3dcp_va_t, m3dcp_bi_t, m3dcp_vi_t = means the command has n times a bone index and vertex index pair.
3, 10, 20, 11, 21, 12, 22
```

Technical Commands
------------------

| Id  | Keyword    | Arguments           | Description                                           |
|----:|------------|---------------------|-------------------------------------------------------|
|   0 | "use"      | mi_t                | use material                                          |
|   1 | "inc"      | hi_t vi_t vi_t      | include a shape at position with rotation and scaling |
|   2 | "bone"     | bi_t vi_t vi_t      | include part of the polygon mesh                      |

The second vi_t parameter must point to a quaternion. These do not define a shape per se, rather references other chunks.

Approximation Parameters
------------------------

Curve and Surface commands (see below) may have parameter commands. Those are either approximation parameters (one can be used per
curve / surface), or modifier parameters (more allowed per curve / surface). These parameter commands must preceed the curve /
surface command, and they only apply to the first curve / surface command that follows them.

| Id  | Keyword    | Arguments           | Description                                           |
|----:|------------|---------------------|-------------------------------------------------------|
|   3 | "div"      | vc_t                | specifies a constant parametric subdivision for u, v  |
|   4 | "sub"      | vc_t vc_t           | specifies constant parametric subdivision for u, v    |
|   5 | "len"      | vc_t                | specifies a constant spatial subdivision              |
|   6 | "dist"     | vc_t vc_t           | specifies a maximum distance and maximum angle        |

With Wavefront OBJ equivalents, "div (res)" is the same as `ctech cparm (res)` and `stech cparmb (uvres)`, while
"sub (ures) (vres)" equals to `stech cparma (ures) (vres)`, "len (maxlen)" is the same as `ctech cspace (maxlen)` and
`stech cspace (maxlen)`, finally "dist (maxdist) (maxangle)" equals to `ctech curv (maxdist) (maxangle)` and `stech
curv (maxdist) (maxangle)`. M3D does not use different commands for "ctech" and "stech", it is simply a matter of
which command's subcommands they are.

Modifier Parameters
-------------------

| Id  | Keyword    | Arguments           | Description                                           |
|----:|------------|---------------------|-------------------------------------------------------|
|   7 | "degu"     | i1_t                | degree for u                                          |
|   8 | "deg"      | i1_t i1_t           | degree for both u, v                                  |
|   9 | "rangeu"   | ti_t                | range for u                                           |
|  10 | "range"    | ti_t ti_t           | range for both u, v                                   |
|  11 | "paru"     | va_t vc_t           | specify knot vectors for u                            |
|  12 | "parv"     | va_t vc_t           | specify knot vectors for v                            |
|  13 | "trim"     | va_t ti_t i1_t      | specify outer trimming curve                          |
|  14 | "hole"     | va_t ti_t i1_t      | specify inner trimming curve                          |
|  15 | "scrv"     | va_t ti_t i1_t      | specify a single spacial curve                        |
|  16 | "sp"       | va_t vi_t           | specify special points which must be on the surface   |

For the last three, i1_t indexes a previous curve command in this shape, and ti_t selects two coordinates from tmap
which must be interpreted as u = u0, v = u1. Wavefront OBJ equivalents are pretty much the same, but there `deg` is
allowed to have one parameter only, and "range" is included in `curv` and `surf` commands as first arguments. The "paru"
is called `parm u`, and "parv" is `parm v` in OBJ.

Curve Commands
--------------

Curve commands do not define any shape, they are only helpers to define trimming in surfaces. Only surfaces have visual
representation.

| Id  | Keyword    | Arguments           | Description                          |
|----:|------------|---------------------|--------------------------------------|
|  17 | "bez1"     | va_t vi_t           | bezier1d(\[control points])          |
|  18 | "bsp1"     | va_t vi_t           | bspline1d(\[control points])         |
|  19 | "bez2"     | va_t vi_t           | bezier2d(\[control points])          |
|  20 | "bsp2"     | va_t vi_t           | bspline2d(\[control points])         |

Wavefront OBJ equivalents are a bit more complicated,
```
cstype rat {bezier|bspline}
deg n
curv u0, u1, [control points]
[modifiers]
end
```
and
```
cstype rat {bezier|bspline}
deg n m
curv2 [control points]
[modifiers]
end
```

Surface Commands
----------------

Rational Bezier surface (bezier3d). M3D does not store non-rational shapes, if you need one, use vertices
with the same w component. NURBS is a non-uniform rational B-spline surface (bspline3d).

| Id  | Keyword    | Arguments             | Description                             |
|----:|------------|-----------------------|-----------------------------------------|
|  21 | "bez"      | va_t vi_t             | bez(\[control points])                  |
|  22 | "bezu"     | va_t vi_t ti_t        | bez_uv(\[control, UV])                  |
|  23 | "bezn"     | va_t vi_t vi_t        | bez_normal(\[control, normal])          |
|  24 | "bezun"    | va_t vi_t ti_t vi_t   | bez_uv_normal(\[control, UV, normal])   |
|  25 | "nurbs"    | va_t vi_t             | nurbs(\[control points])                |
|  26 | "nurbsu"   | va_t vi_t ti_t        | nurbs_uv(\[control, UV])                |
|  27 | "nurbsn"   | va_t vi_t vi_t        | nurbs_normal(\[control, normal])        |
|  28 | "nurbsun"  | va_t vi_t ti_t vi_t   | nurbs_uv_normal(\[control, UV, normal]) |
|  29 | "conn"     | i1_t ti_t i1_t i1_t ti_t i1_t | connect(surf1, range1, curve1, surf2, range2, curve2) |

Wavefront OBJ equivalents are similar to curves, but uses `surf u0, u1, v0, v1, [control points]` in `cstype ... end` blocks.
The command that connects surfaces is called `con` in OBJ, otherwise identical.

Geometrical Shapes
------------------

| Id  | Keyword    | Arguments           | Description                                           |
|----:|------------|---------------------|-------------------------------------------------------|
|  30 | "line"     | va_t vi_t           | polyline(\[points])                                   |
|  31 | "shpere"   | vi_t vc_t           | shpere(pos, radius)                                   |
|  32 | "cylinder" | vi_t vc_t vi_t vc_t | cylinder(pos1, radius1, pos2, radius2)                |
|  33 | "torus"    | vi_t vi_t vc_t vc_t | torus(pos, ori, radius1, radius2)                     |
|  34 | "cube"     | vi_t vi_t vi_t      | cube(pos1, pos2, pos3) (the bottom 3 points in CCW)   |
| ... | ...        | ...                 | TODO: define more shapes                              |

These define basic, but complex geometric shapes. There are no equivalents in OBJ, except for line, `l`.

