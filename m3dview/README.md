Model 3D Viewer
===============

A very very simple viewer for [Model 3D](https://gitlab.com/bztsrc/model3d/blob/master/docs/m3d_format.md) files.

Main purpose: quickly check a model. It does not support all features and material properties of a M3D file, only vertex colors
and in materials diffuse color and diffuse textures. But it can load complex models, uses lights (so you can check normals), and
shows action animations frame timestamp correctly.

```
Model 3D Viewer by bzt Copyright (C) 2019 MIT license

./m3dview <m3d file>
```

## Compilation

Just run `make`, it will autodetect if you have GLFW, GLUT or SDL2 installed, and uses the appropriate library. GLFW is
preferred and recommended as that's the simplest and most portable. The platform independent part is in `viewer.c`, the other
`.c` files are the firmware drivers. To override the autodetected one, use `DRIVER="MINGW_GLUT" make` for example.

## Controls

| Keybinding         | Description                                        |
|--------------------|----------------------------------------------------|
| mouse left         | drag the model, move the mouse to rotate           |
| mouse middle       | zoom in                                            |
| mouse right        | zoom out                                           |
| mouse scroll       | zoom in / out                                      |
| up/down/left/right | rotate the model                                   |
| page up/page down  | change action to animate                           |
| 0 - 9              | change playback FPS (should not needed, for debug) |
| , / .              | previous / next frame (without time interpolation) |
| space              | toggle continous playback (with interpolation)     |
| Esc, q             | quit                                               |

Note that there's an explicit "action animation" for the bind-pose. By pressing Page Down, you can always select it and see
the pure model without any animations.

