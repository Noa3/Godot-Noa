using GVector3 = Godot.Vector3;
using GQuaternion = Godot.Quaternion;

namespace UnityEngine
{
    // Unity is left-handed (Z forward), Godot right-handed (-Z forward). Mirror along Z, same rule as the scene importer.
    internal static class Convert
    {
        public static GVector3 ToGodot(Vector3 v) => new GVector3(v.x, v.y, -v.z);
        public static Vector3 ToUnity(GVector3 v) => new Vector3(v.X, v.Y, -v.Z);
        public static GQuaternion ToGodot(Quaternion q) => new GQuaternion(-q.x, -q.y, q.z, q.w);
        public static Quaternion ToUnity(GQuaternion q) => new Quaternion(-q.X, -q.Y, q.Z, q.W);
    }
}
