package com.regoldsrc.regs;

/**
 * Tiny bridge between Android's SensorManager (Java) and the native engine.
 * SDL's NDK sensor path proved unreliable on some devices, so the launcher
 * registers TYPE_GYROSCOPE directly and forwards every sample here.
 */
public final class GyroBridge {
    private GyroBridge() {
    }

    public static native void nativeOnGyro(float x, float y, float z, long timestampNanos, int rotation);
}
