# Fixed Function device and frame lifecycle

This folder defines the shared graphics-device contract and coordinates frames, render targets, and recovery. Platform bindings own the native window and device; the render context borrows them, and its calls and destruction stay on the owning window/device thread. API-specific graphics implementations live in the sibling driver folders.
