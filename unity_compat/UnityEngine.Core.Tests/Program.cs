using System;
using UnityEngine;

// Minimal self-checking test program (no test framework needed): exits non-zero on failure.
static class Tests
{
    static int failures;
    static void Check(bool ok, string name) { if (!ok) { failures++; Console.WriteLine("FAIL: " + name); } }
    static bool Near(float a, float b, float eps = 1e-4f) => Math.Abs(a - b) < eps;
    static bool Near(Vector3 a, Vector3 b, float eps = 1e-4f) => Near(a.x, b.x, eps) && Near(a.y, b.y, eps) && Near(a.z, b.z, eps);

    static int Main()
    {
        // Rotating forward (+Z) by +90 deg around Y in a left-handed system points to +X (right).
        { var v2 = Vector2.zero; v2.Set(1f, 2f); Check(v2.x == 1f && v2.y == 2f, "Vector2.Set"); }
        Check(Near(Quaternion.Euler(0, 90, 0) * Vector3.forward, Vector3.right), "yaw 90 -> right");
        // Pitch +90 around X turns forward to -Y (down) in Unity.
        Check(Near(Quaternion.Euler(90, 0, 0) * Vector3.forward, Vector3.down), "pitch 90 -> down");
        // Roll +90 around Z turns right to -Y... (up -> left in Unity: clockwise looking along +Z).
        Check(Near(Quaternion.Euler(0, 0, 90) * Vector3.up, Vector3.left), "roll 90: up -> left");

        // Euler order is Z, X, Y.
        var q = Quaternion.Euler(30, 60, 90);
        var expected = Quaternion.AngleAxis(60, Vector3.up) * Quaternion.AngleAxis(30, Vector3.right) * Quaternion.AngleAxis(90, Vector3.forward);
        Check(q == expected, "euler order ZXY");

        // eulerAngles round trip.
        foreach (var e in new[] { new Vector3(10, 20, 30), new Vector3(45, 270, 5), new Vector3(0, 0, 0), new Vector3(300, 10, 200) })
        {
            var back = Quaternion.Euler(e).eulerAngles;
            Check(Quaternion.Euler(back) == Quaternion.Euler(e), "euler roundtrip " + e);
        }
        var look = Quaternion.LookRotation(new Vector3(1, 0, 1));
        Check(Near(look * Vector3.forward, new Vector3(1, 0, 1).normalized), "LookRotation forward");
        Check(Near(Quaternion.LookRotation(Vector3.forward) * Vector3.up, Vector3.up), "LookRotation identity up");

        Check(Near(Vector3.Cross(Vector3.right, Vector3.up), Vector3.forward), "cross right x up = forward (same formula as Unity)");
        Check(Near(Vector3.Angle(Vector3.right, Vector3.up), 90f), "angle");
        Check(Near(Mathf.DeltaAngle(350, 10), 20f), "deltaangle");
        Check(Near(Mathf.Repeat(-1f, 3f), 2f), "repeat");
        Check(Near(Mathf.PingPong(4f, 3f), 2f), "pingpong");
        float vel = 0f; float p = 0f;
        for (int i = 0; i < 300; i++) p = Mathf.SmoothDamp(p, 10f, ref vel, 0.3f, float.PositiveInfinity, 0.02f);
        Check(Near(p, 10f, 0.01f), "smoothdamp converges");
        Check(Mathf.Approximately(0.1f + 0.2f, 0.3f), "approximately");

        Check(Near(Vector2.Angle(Vector2.right, Vector2.up), 90f), "vec2 angle");
        Check((Vector3)new Vector2(1, 2) == new Vector3(1, 2, 0), "vec2->vec3");
        Check(Color.Lerp(Color.black, Color.white, 0.5f) == new Color(0.5f, 0.5f, 0.5f, 1f), "color lerp");
        Time.timeScale = 0.5f; Time.InternalBeginFrame(0.02f);
        Check(Near(Time.deltaTime, 0.01f) && Near(Time.unscaledDeltaTime, 0.02f) && Time.frameCount == 1, "time scale");
        UnityEngine.Random.InitState(1);
        bool inRange = true;
        for (int i = 0; i < 1000; i++) { int r = UnityEngine.Random.Range(0, 3); float f = UnityEngine.Random.Range(2f, 4f); inRange &= r >= 0 && r < 3 && f >= 2f && f <= 4f; }
        Check(inRange, "random ranges");
        Check(UnityEngine.Random.onUnitSphere.magnitude > 0.99f, "unit sphere");

        // FromToRotation turns one direction into the other, also for opposite directions.
        var from = new Vector3(1, 2, 3).normalized; var to = new Vector3(-2, 0.5f, 1).normalized;
        Check(Near(Quaternion.FromToRotation(from, to) * from, to), "FromToRotation");
        Check(Near(Quaternion.FromToRotation(Vector3.up, Vector3.down) * Vector3.up, Vector3.down), "FromToRotation opposite");
        Check(Quaternion.FromToRotation(Vector3.forward, Vector3.forward) == Quaternion.identity, "FromToRotation same");
        Check(Quaternion.Angle(Quaternion.identity, Quaternion.LerpUnclamped(Quaternion.identity, Quaternion.Euler(0, 90, 0), 2f)) > 100f, "LerpUnclamped goes past the target");
        // SignedAngle: positive counter-clockwise for Vector2, around the axis for Vector3 (clockwise seen along it).
        Check(Near(Vector2.SignedAngle(Vector2.right, Vector2.up), 90f), "Vector2.SignedAngle +90");
        Check(Near(Vector2.SignedAngle(Vector2.up, Vector2.right), -90f), "Vector2.SignedAngle -90");
        Check(Near(Vector3.SignedAngle(Vector3.forward, Vector3.right, Vector3.up), 90f), "Vector3.SignedAngle +90 around up");
        Check(Near(Vector3.SignedAngle(Vector3.right, Vector3.forward, Vector3.up), -90f), "Vector3.SignedAngle -90 around up");
        Check(Near(Vector2.ClampMagnitude(new Vector2(3, 4), 2f).magnitude, 2f) && Vector2.ClampMagnitude(new Vector2(1, 0), 2f) == new Vector2(1, 0), "Vector2.ClampMagnitude");
        Check(Vector2.Min(new Vector2(1, 5), new Vector2(3, 2)) == new Vector2(1, 2) && Vector2.Max(new Vector2(1, 5), new Vector2(3, 2)) == new Vector2(3, 5), "Vector2.Min/Max");
        Check(Near(Vector3.Magnitude(new Vector3(2, 3, 6)), 7f), "Vector3.Magnitude");

        Console.WriteLine(failures == 0 ? "ALL OK" : failures + " FAILED");
        return failures;
    }
}
