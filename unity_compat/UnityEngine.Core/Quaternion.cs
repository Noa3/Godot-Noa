using System;

namespace UnityEngine
{
    public struct Quaternion : IEquatable<Quaternion>
    {
        public float x, y, z, w;
        public Quaternion(float x, float y, float z, float w) { this.x = x; this.y = y; this.z = z; this.w = w; }

        public static Quaternion identity => new Quaternion(0, 0, 0, 1);

        public static float Dot(Quaternion a, Quaternion b) => a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;

        public static Quaternion AngleAxis(float angle, Vector3 axis)
        {
            axis = axis.normalized;
            float half = angle * Mathf.Deg2Rad * 0.5f;
            float s = Mathf.Sin(half);
            return new Quaternion(axis.x * s, axis.y * s, axis.z * s, Mathf.Cos(half));
        }

        // Unity applies Euler rotations in the order Z, then X, then Y (degrees).
        public static Quaternion Euler(float x, float y, float z)
        {
            Quaternion qx = AngleAxis(x, Vector3.right);
            Quaternion qy = AngleAxis(y, Vector3.up);
            Quaternion qz = AngleAxis(z, Vector3.forward);
            return qy * qx * qz;
        }
        public static Quaternion Euler(Vector3 e) => Euler(e.x, e.y, e.z);

        public Vector3 eulerAngles
        {
            get
            {
                // Rotation matrix of R = Ry * Rx * Rz in a left-handed system.
                float xx = x * x, yy = y * y, zz = z * z;
                float m12 = 2f * (y * z - x * w);   // -sin(X)
                float sinX = -m12;
                Vector3 e;
                if (Mathf.Abs(sinX) < 0.999999f)
                {
                    e.x = Mathf.Asin(Mathf.Clamp(sinX, -1f, 1f));
                    e.y = Mathf.Atan2(2f * (x * z + y * w), 1f - 2f * (xx + yy));
                    e.z = Mathf.Atan2(2f * (x * y + z * w), 1f - 2f * (xx + zz));
                }
                else
                {
                    // Gimbal lock: put everything into Y.
                    e.x = sinX > 0 ? Mathf.PI / 2f : -Mathf.PI / 2f;
                    e.y = Mathf.Atan2(-2f * (x * z - y * w), 1f - 2f * (yy + zz));
                    e.z = 0f;
                }
                return new Vector3(Norm(e.x * Mathf.Rad2Deg), Norm(e.y * Mathf.Rad2Deg), Norm(e.z * Mathf.Rad2Deg));
            }
        }
        static float Norm(float deg) { deg %= 360f; return deg < 0f ? deg + 360f : deg; }

        public Quaternion normalized
        {
            get
            {
                float m = Mathf.Sqrt(Dot(this, this));
                return m < 1E-15f ? identity : new Quaternion(x / m, y / m, z / m, w / m);
            }
        }
        public static Quaternion Inverse(Quaternion q) => new Quaternion(-q.x, -q.y, -q.z, q.w);

        public static Quaternion operator *(Quaternion a, Quaternion b) => new Quaternion(
            a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
            a.w * b.y + a.y * b.w + a.z * b.x - a.x * b.z,
            a.w * b.z + a.z * b.w + a.x * b.y - a.y * b.x,
            a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z);

        public static Vector3 operator *(Quaternion q, Vector3 v)
        {
            Vector3 u = new Vector3(q.x, q.y, q.z);
            Vector3 t = 2f * Vector3.Cross(u, v);
            return v + q.w * t + Vector3.Cross(u, t);
        }

        public static Quaternion Slerp(Quaternion a, Quaternion b, float t) => SlerpUnclamped(a, b, Mathf.Clamp01(t));
        public static Quaternion SlerpUnclamped(Quaternion a, Quaternion b, float t)
        {
            float d = Dot(a, b);
            if (d < 0f) { b = new Quaternion(-b.x, -b.y, -b.z, -b.w); d = -d; }
            float k0, k1;
            if (d > 0.9995f) { k0 = 1f - t; k1 = t; }
            else
            {
                float theta = Mathf.Acos(d);
                float s = Mathf.Sin(theta);
                k0 = Mathf.Sin((1f - t) * theta) / s;
                k1 = Mathf.Sin(t * theta) / s;
            }
            return new Quaternion(a.x * k0 + b.x * k1, a.y * k0 + b.y * k1, a.z * k0 + b.z * k1, a.w * k0 + b.w * k1).normalized;
        }
        public static Quaternion LerpUnclamped(Quaternion a, Quaternion b, float t)
        {
            if (Dot(a, b) < 0f) b = new Quaternion(-b.x, -b.y, -b.z, -b.w);
            return new Quaternion(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t).normalized;
        }
        // The rotation that turns direction "from" into direction "to" by the shortest arc.
        public static Quaternion FromToRotation(Vector3 from, Vector3 to)
        {
            float m = Mathf.Sqrt(from.sqrMagnitude * to.sqrMagnitude);
            if (m < 1E-15f) return identity;
            float d = Vector3.Dot(from, to) / m;
            if (d < -0.999999f)
            {
                // Opposite directions: half a turn around any axis perpendicular to "from".
                var axis = Vector3.Cross(Vector3.right, from);
                if (axis.sqrMagnitude < 1E-6f) axis = Vector3.Cross(Vector3.up, from);
                return AngleAxis(180f, axis.normalized);
            }
            var c = Vector3.Cross(from, to);
            return new Quaternion(c.x, c.y, c.z, m + Vector3.Dot(from, to)).normalized;
        }
        public static Quaternion Lerp(Quaternion a, Quaternion b, float t)
        {
            t = Mathf.Clamp01(t);
            if (Dot(a, b) < 0f) b = new Quaternion(-b.x, -b.y, -b.z, -b.w);
            return new Quaternion(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t).normalized;
        }
        public static float Angle(Quaternion a, Quaternion b)
        {
            float d = Mathf.Min(Mathf.Abs(Dot(a, b)), 1f);
            return Mathf.Acos(d) * 2f * Mathf.Rad2Deg;
        }
        public static Quaternion RotateTowards(Quaternion from, Quaternion to, float maxDegreesDelta)
        {
            float angle = Angle(from, to);
            if (angle == 0f) return to;
            return SlerpUnclamped(from, to, Mathf.Min(1f, maxDegreesDelta / angle));
        }
        public static Quaternion LookRotation(Vector3 forward, Vector3 upwards)
        {
            forward = forward.normalized;
            if (forward.sqrMagnitude < 1E-10f) return identity;
            Vector3 right = Vector3.Cross(upwards, forward).normalized;
            if (right.sqrMagnitude < 1E-10f) right = Vector3.Cross(Vector3.up == upwards ? Vector3.forward : Vector3.up, forward).normalized;
            Vector3 up = Vector3.Cross(forward, right);
            // Columns of the rotation matrix are right, up, forward.
            float m00 = right.x, m01 = up.x, m02 = forward.x;
            float m10 = right.y, m11 = up.y, m12 = forward.y;
            float m20 = right.z, m21 = up.z, m22 = forward.z;
            float tr = m00 + m11 + m22;
            Quaternion q;
            if (tr > 0f)
            {
                float s = Mathf.Sqrt(tr + 1f) * 2f;
                q = new Quaternion((m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s, 0.25f * s);
            }
            else if (m00 > m11 && m00 > m22)
            {
                float s = Mathf.Sqrt(1f + m00 - m11 - m22) * 2f;
                q = new Quaternion(0.25f * s, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s);
            }
            else if (m11 > m22)
            {
                float s = Mathf.Sqrt(1f + m11 - m00 - m22) * 2f;
                q = new Quaternion((m01 + m10) / s, 0.25f * s, (m12 + m21) / s, (m02 - m20) / s);
            }
            else
            {
                float s = Mathf.Sqrt(1f + m22 - m00 - m11) * 2f;
                q = new Quaternion((m02 + m20) / s, (m12 + m21) / s, 0.25f * s, (m10 - m01) / s);
            }
            return q.normalized;
        }
        public static Quaternion LookRotation(Vector3 forward) => LookRotation(forward, Vector3.up);

        public static bool operator ==(Quaternion a, Quaternion b) => Dot(a, b) > 0.999999f;
        public static bool operator !=(Quaternion a, Quaternion b) => !(a == b);
        public bool Equals(Quaternion o) => x == o.x && y == o.y && z == o.z && w == o.w;
        public override bool Equals(object o) => o is Quaternion q && Equals(q);
        public override int GetHashCode() => HashCode.Combine(x, y, z, w);
        public override string ToString() => $"({x:F1}, {y:F1}, {z:F1}, {w:F1})";
    }
}
