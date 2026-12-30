using GVector3 = Godot.Vector3;
using GQuaternion = Godot.Quaternion;

namespace UnityEngine
{
    // Unity is left-handed (Z forward), Godot right-handed (-Z forward). Mirror along Z, same rule as the scene importer.
    internal static class UnityConvert
    {
        public static GVector3 ToGodot(Vector3 v) => new GVector3(v.x, v.y, -v.z);
        public static Vector3 ToUnity(GVector3 v) => new Vector3(v.X, v.Y, -v.Z);
        // 2D scenes: 1 Unity unit = 100 pixels, Unity is y up, Godot 2D is y down; rotation about z is mirrored.
        public const float PixelsPerUnit = 100f;
        public static Godot.Vector2 ToGodot2(Vector2 v) => new Godot.Vector2(v.x * PixelsPerUnit, -v.y * PixelsPerUnit);
        public static Vector2 ToUnity2(Godot.Vector2 v) => new Vector2(v.X / PixelsPerUnit, -v.Y / PixelsPerUnit);
        public static Vector3 ToUnity2D3(Godot.Vector2 v) => new Vector3(v.X / PixelsPerUnit, -v.Y / PixelsPerUnit, 0f);
        public static float ToUnityDegrees(float godotRadians) => -(float)(godotRadians * 180.0 / System.Math.PI);
        public static float ToGodotRadians(float unityDegrees) => -(float)(unityDegrees * System.Math.PI / 180.0);
        public static GQuaternion ToGodot(Quaternion q) => new GQuaternion(-q.x, -q.y, q.z, q.w);
        public static Quaternion ToUnity(GQuaternion q) => new Quaternion(-q.X, -q.Y, q.Z, q.W);
    }
}
