Model 3D Viewer
===============

A web based [Model 3D file viewer](https://bztsrc.gitlab.io/model3d/viewer), provides the same functionality as the
[m3dview](https://gitlab.com/bztsrc/model3d/tree/master/m3dview) utility, but uses WebGL interface with GLES and compiled
for WebAssembly.

TODO: for some reason, action animations contain garbage. Not sure why, exactly the same code compiled as native m3dview
works perfectly... Viewing animations are disabled for now. There's also some issue with the textures, but color materials
work.

