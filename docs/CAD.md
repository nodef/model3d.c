CAD Data in Model 3D Files
==========================

The [Model 3D](https://gitlab.com/bztsrc/model3d/blob/master/docs/m3d_format.md) format is capable of storing CAD-related
information and basic meta information. This document summarize them and their usage.

Shapes
------

For CAD, it is preferable to use [shapes](https://gitlab.com/bztsrc/model3d/blob/master/docs/shape.md) instead of polygon meshes.
Shapes can store geometrical shapes (hence the name) and Bezier surfaces as well as NURBS. Shape definitions are recursive, you
can include a geometry into the shape-space again but with different position and orientation. It is also possible to include part
of the mesh into shape-space.

Grouping Mesh for Inclusion
---------------------------

Unlike shapes which are groupped by design, meshes aren't. So you can select parts of the mesh by a start face index and the
number of polygons to include.

Annotation Labels
-----------------

The M3D format is capable of storing labels for vertices. It is advisable to add a new vertex in shape-space for each label,
but not necessary. The exporter will detect if the additional vertex is the same as the one in the shape, and it will only
store it once.

Labels can be grouped together in layers, a color assigned to them, and they can be translated into several languages. M3D file
stores all strings as UTF-8, so international texts shouldn't be a problem.

For translation, a 5 character language code can be given in the form "xx_XX" like "en_US" and "en_GB". If translations are used,
then there should be identical label groups in the file with the same layer identifier and vertex list, but with different string
offsets and language code. It is possible to define entirely different annotations for each language (even with different number
of vertices or different grouping), but highly discouraged.

Labels should be visualized as texts listed on the left and on the right of the model, underlined in the given color and
with the underline's ending connected to the vertex. Those connections must not cross each other.

Materials
---------

M3D material definitions are flexible. If material name is not enough to uniquely identify a physical material for some reason,
then PBR properties can help you: there's a property for roughness and thickness for example in addition to standard 3D model
material properties like diffuse color. If those are not enough, [let me know](https://gitlab.com/bztsrc/model3d/issues) and I'll
add a new property type. See [Model 3D](https://gitlab.com/bztsrc/model3d/blob/master/docs/m3d_format.md) specification section
Materials.

Meta Information
----------------

Any kind of UTF-8 encoded meta information can be embeded into M3D files. There's a description field for that, which must store
the meta information in the following structure: first line is magic, identifies the scheme (defines available keywords). Other
lines contain "(keyword)=(value)" pairs, one assignment per line. Regardless to the scheme, one keyword,
"GENERATOR=(CADsoftware unixname)-(version)" always recognized. The keywords must not contain space, whitespaces at the
beginning of the line and around "=" not allowed. The format of the value otherwise is free-form, depends on the keyword. If the
first line is not recognized as a scheme magic, then the description is an entirely free-form comment (but empty lines not allowed)
and does not contain CAD-related information. Currently one scheme is defined, "ISO-10303-21", which is followed by any
model-related assignment that is allowed in STEP file "DATA;" blocks and which does not describe geometry. Comments in the
description must be removed, it should be easily parsable by programs, not by humans.

Note that aside from the description field, there's a designated model's name, license and author field in the files.
See [Model 3D](https://gitlab.com/bztsrc/model3d/blob/master/docs/m3d_format.md) specification section String Table.

Preview
-------

To help quickly choosing the right model, CAD software can embed and load a preview image of the model in PNG format.

Converting STEP Files into M3D
==============================

The [m3dconv](https://gitlab.com/bztsrc/model3d/tree/master/m3dconv) utility is capable of reading geometry and topology data
from [ISO-10303-21-4](https://www.iso.org/standard/76142.html) files, or informally (but much more commonly) called STEP files
with the extension .stp and .step.

The parsing starts at `ADVANCED_BREP_SHAPE_REPRESENTATION`. If that not found, then it fallbacks to `MANIFOLD_SOLID_BREP`.
If neither that can't be found, then as a final resort, the importer collects `CLOSED_SHELL` entities. Once the closed shells
are known, each is converted into a separate M3D shape, using the following geometry records in them:

| STEP Entity     | Description                     |
|-----------------|---------------------------------|
| `ADVANCED_FACE` | contains a list of more records |

