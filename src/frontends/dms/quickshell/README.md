# Quickshell types for dux-qml-common

dux-qml-common (`third_party/dux-qml-common`) is written for Quickshell. loom-dms runs it in its own Qt engine, so
these modules supply the few Quickshell types its widgets use, under the same import names.

- Copied unchanged from dux-qt-runtime 7f84b7ed (LGPL-3.0, `LICENSE`): `scriptmodel.*`, `spring.hpp`,
  `widgets/ClippingRectangle.qml`, `widgets/IconImage.qml`, `widgets/cliprect.*`, `widgets/shaders/cliprect.frag`.
- Written for Loom: everything else. `PopupWindow` is a popup inside the window (the library only ever makes it as big as
  the window), and `BackgroundEffect.blurRegion` is taken and does nothing, as in dux-qt-runtime without Wayland.

A submodule update that uses a new Quickshell type fails to load with "... is not a type": add it here.
