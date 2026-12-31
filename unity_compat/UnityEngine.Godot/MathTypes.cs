using System;

// Value types of UnityEngine that scripts use all the time. Written from Unity's documented behavior.
namespace UnityEngine
{
    public enum LogType { Error, Assert, Warning, Log, Exception }

    public enum SendMessageOptions { RequireReceiver, DontRequireReceiver }

    public struct Vector4 : IEquatable<Vector4>
    {
        public float x, y, z, w;
        public Vector4(float x, float y, float z, float w) { this.x = x; this.y = y; this.z = z; this.w = w; }
        public Vector4(float x, float y, float z) { this.x = x; this.y = y; this.z = z; w = 0f; }
        public Vector4(float x, float y) { this.x = x; this.y = y; z = 0f; w = 0f; }

        public static Vector4 zero => new Vector4(0, 0, 0, 0);
        public static Vector4 one => new Vector4(1, 1, 1, 1);

        public float this[int i]
        {
            get => i switch { 0 => x, 1 => y, 2 => z, 3 => w, _ => throw new IndexOutOfRangeException("Invalid Vector4 index!") };
            set { switch (i) { case 0: x = value; break; case 1: y = value; break; case 2: z = value; break; case 3: w = value; break; default: throw new IndexOutOfRangeException("Invalid Vector4 index!"); } }
        }

        public float sqrMagnitude => x * x + y * y + z * z + w * w;
        public float magnitude => Mathf.Sqrt(sqrMagnitude);
        public Vector4 normalized { get { var v = this; v.Normalize(); return v; } }
        public static Vector4 MoveTowards(Vector4 current, Vector4 target, float maxDistanceDelta)
        {
            var d = target - current; float m = d.magnitude;
            return m <= maxDistanceDelta || m < 1E-05f ? target : current + d / m * maxDistanceDelta;
        }
        public void Normalize() { float m = magnitude; if (m > 1E-05f) { x /= m; y /= m; z /= m; w /= m; } else { x = y = z = w = 0f; } }
        public void Set(float nx, float ny, float nz, float nw) { x = nx; y = ny; z = nz; w = nw; }

        public static float Dot(Vector4 a, Vector4 b) => a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
        public static float Distance(Vector4 a, Vector4 b) => (a - b).magnitude;
        public static Vector4 Lerp(Vector4 a, Vector4 b, float t) { t = Mathf.Clamp01(t); return new Vector4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t); }
        public static Vector4 Scale(Vector4 a, Vector4 b) => new Vector4(a.x * b.x, a.y * b.y, a.z * b.z, a.w * b.w);

        public static Vector4 operator +(Vector4 a, Vector4 b) => new Vector4(a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w);
        public static Vector4 operator -(Vector4 a, Vector4 b) => new Vector4(a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w);
        public static Vector4 operator -(Vector4 a) => new Vector4(-a.x, -a.y, -a.z, -a.w);
        public static Vector4 operator *(Vector4 a, float d) => new Vector4(a.x * d, a.y * d, a.z * d, a.w * d);
        public static Vector4 operator *(float d, Vector4 a) => a * d;
        public static Vector4 operator /(Vector4 a, float d) => new Vector4(a.x / d, a.y / d, a.z / d, a.w / d);
        public static bool operator ==(Vector4 a, Vector4 b) => (a - b).sqrMagnitude < 9.99999944E-11f;
        public static bool operator !=(Vector4 a, Vector4 b) => !(a == b);
        public static implicit operator Vector4(Vector3 v) => new Vector4(v.x, v.y, v.z, 0f);
        public static implicit operator Vector3(Vector4 v) => new Vector3(v.x, v.y, v.z);
        public static implicit operator Vector4(Vector2 v) => new Vector4(v.x, v.y, 0f, 0f);
        public static implicit operator Vector2(Vector4 v) => new Vector2(v.x, v.y);

        public bool Equals(Vector4 o) => x == o.x && y == o.y && z == o.z && w == o.w;
        public override bool Equals(object o) => o is Vector4 v && Equals(v);
        public override int GetHashCode() => HashCode.Combine(x, y, z, w);
        public override string ToString() => $"({x:F1}, {y:F1}, {z:F1}, {w:F1})";
    }

    public struct Vector2Int : IEquatable<Vector2Int>
    {
        public int x, y;
        public Vector2Int(int x, int y) { this.x = x; this.y = y; }
        public static Vector2Int zero => new Vector2Int(0, 0);
        public static Vector2Int one => new Vector2Int(1, 1);
        public static Vector2Int up => new Vector2Int(0, 1);
        public static Vector2Int down => new Vector2Int(0, -1);
        public static Vector2Int left => new Vector2Int(-1, 0);
        public static Vector2Int right => new Vector2Int(1, 0);
        public float magnitude => Mathf.Sqrt(x * x + y * y);
        public int sqrMagnitude => x * x + y * y;
        public void Set(int nx, int ny) { x = nx; y = ny; }
        public static float Distance(Vector2Int a, Vector2Int b) => (a - b).magnitude;
        public static Vector2Int Min(Vector2Int a, Vector2Int b) => new Vector2Int(Mathf.Min(a.x, b.x), Mathf.Min(a.y, b.y));
        public static Vector2Int Max(Vector2Int a, Vector2Int b) => new Vector2Int(Mathf.Max(a.x, b.x), Mathf.Max(a.y, b.y));
        public static Vector2Int FloorToInt(Vector2 v) => new Vector2Int(Mathf.FloorToInt(v.x), Mathf.FloorToInt(v.y));
        public static Vector2Int CeilToInt(Vector2 v) => new Vector2Int(Mathf.CeilToInt(v.x), Mathf.CeilToInt(v.y));
        public static Vector2Int RoundToInt(Vector2 v) => new Vector2Int(Mathf.RoundToInt(v.x), Mathf.RoundToInt(v.y));
        public int this[int i] { get => i == 0 ? x : y; set { if (i == 0) x = value; else y = value; } }
        public static Vector2Int operator +(Vector2Int a, Vector2Int b) => new Vector2Int(a.x + b.x, a.y + b.y);
        public static Vector2Int operator -(Vector2Int a, Vector2Int b) => new Vector2Int(a.x - b.x, a.y - b.y);
        public static Vector2Int operator *(Vector2Int a, int d) => new Vector2Int(a.x * d, a.y * d);
        public static Vector2Int operator *(int d, Vector2Int a) => a * d;
        public static Vector2Int operator /(Vector2Int a, int d) => new Vector2Int(a.x / d, a.y / d);
        public static bool operator ==(Vector2Int a, Vector2Int b) => a.x == b.x && a.y == b.y;
        public static bool operator !=(Vector2Int a, Vector2Int b) => !(a == b);
        public static implicit operator Vector2(Vector2Int v) => new Vector2(v.x, v.y);
        public static explicit operator Vector3Int(Vector2Int v) => new Vector3Int(v.x, v.y, 0);
        public bool Equals(Vector2Int o) => x == o.x && y == o.y;
        public override bool Equals(object o) => o is Vector2Int v && Equals(v);
        public override int GetHashCode() => HashCode.Combine(x, y);
        public override string ToString() => $"({x}, {y})";
    }

    public struct Vector3Int : IEquatable<Vector3Int>
    {
        public int x, y, z;
        public Vector3Int(int x, int y, int z) { this.x = x; this.y = y; this.z = z; }
        public Vector3Int(int x, int y) { this.x = x; this.y = y; z = 0; }
        public static Vector3Int zero => new Vector3Int(0, 0, 0);
        public static Vector3Int one => new Vector3Int(1, 1, 1);
        public static Vector3Int up => new Vector3Int(0, 1, 0);
        public static Vector3Int down => new Vector3Int(0, -1, 0);
        public static Vector3Int left => new Vector3Int(-1, 0, 0);
        public static Vector3Int right => new Vector3Int(1, 0, 0);
        public static Vector3Int forward => new Vector3Int(0, 0, 1);
        public static Vector3Int back => new Vector3Int(0, 0, -1);
        public float magnitude => Mathf.Sqrt(x * x + y * y + z * z);
        public int sqrMagnitude => x * x + y * y + z * z;
        public void Set(int nx, int ny, int nz) { x = nx; y = ny; z = nz; }
        public static float Distance(Vector3Int a, Vector3Int b) => (a - b).magnitude;
        public static Vector3Int Min(Vector3Int a, Vector3Int b) => new Vector3Int(Mathf.Min(a.x, b.x), Mathf.Min(a.y, b.y), Mathf.Min(a.z, b.z));
        public static Vector3Int Max(Vector3Int a, Vector3Int b) => new Vector3Int(Mathf.Max(a.x, b.x), Mathf.Max(a.y, b.y), Mathf.Max(a.z, b.z));
        public static Vector3Int FloorToInt(Vector3 v) => new Vector3Int(Mathf.FloorToInt(v.x), Mathf.FloorToInt(v.y), Mathf.FloorToInt(v.z));
        public static Vector3Int CeilToInt(Vector3 v) => new Vector3Int(Mathf.CeilToInt(v.x), Mathf.CeilToInt(v.y), Mathf.CeilToInt(v.z));
        public static Vector3Int RoundToInt(Vector3 v) => new Vector3Int(Mathf.RoundToInt(v.x), Mathf.RoundToInt(v.y), Mathf.RoundToInt(v.z));
        public int this[int i] { get => i == 0 ? x : i == 1 ? y : z; set { if (i == 0) x = value; else if (i == 1) y = value; else z = value; } }
        public static Vector3Int operator +(Vector3Int a, Vector3Int b) => new Vector3Int(a.x + b.x, a.y + b.y, a.z + b.z);
        public static Vector3Int operator -(Vector3Int a, Vector3Int b) => new Vector3Int(a.x - b.x, a.y - b.y, a.z - b.z);
        public static Vector3Int operator *(Vector3Int a, int d) => new Vector3Int(a.x * d, a.y * d, a.z * d);
        public static Vector3Int operator *(int d, Vector3Int a) => a * d;
        public static Vector3Int operator /(Vector3Int a, int d) => new Vector3Int(a.x / d, a.y / d, a.z / d);
        public static bool operator ==(Vector3Int a, Vector3Int b) => a.x == b.x && a.y == b.y && a.z == b.z;
        public static bool operator !=(Vector3Int a, Vector3Int b) => !(a == b);
        public static implicit operator Vector3(Vector3Int v) => new Vector3(v.x, v.y, v.z);
        public static explicit operator Vector2Int(Vector3Int v) => new Vector2Int(v.x, v.y);
        public bool Equals(Vector3Int o) => x == o.x && y == o.y && z == o.z;
        public override bool Equals(object o) => o is Vector3Int v && Equals(v);
        public override int GetHashCode() => HashCode.Combine(x, y, z);
        public override string ToString() => $"({x}, {y}, {z})";
    }

    public struct RectInt : IEquatable<RectInt>
    {
        public int x, y, width, height;
        public RectInt(int x, int y, int width, int height) { this.x = x; this.y = y; this.width = width; this.height = height; }
        public Vector2Int position { get => new Vector2Int(x, y); set { x = value.x; y = value.y; } }
        public Vector2Int size { get => new Vector2Int(width, height); set { width = value.x; height = value.y; } }
        public int xMin { get => x; set { width += x - value; x = value; } }
        public int yMin { get => y; set { height += y - value; y = value; } }
        public int xMax { get => x + width; set => width = value - x; }
        public int yMax { get => y + height; set => height = value - y; }
        public Vector2 center => new Vector2(x + width / 2f, y + height / 2f);
        public bool Contains(Vector2Int p) => p.x >= xMin && p.y >= yMin && p.x < xMax && p.y < yMax;
        public bool Overlaps(RectInt o) => o.xMin < xMax && o.xMax > xMin && o.yMin < yMax && o.yMax > yMin;
        public bool Equals(RectInt o) => x == o.x && y == o.y && width == o.width && height == o.height;
        public override bool Equals(object o) => o is RectInt r && Equals(r);
        public override int GetHashCode() => HashCode.Combine(x, y, width, height);
        public static bool operator ==(RectInt a, RectInt b) => a.Equals(b);
        public static bool operator !=(RectInt a, RectInt b) => !a.Equals(b);
    }

    public struct Bounds : IEquatable<Bounds>
    {
        Vector3 m_Center;
        Vector3 m_Extents;
        public Bounds(Vector3 center, Vector3 size) { m_Center = center; m_Extents = size * 0.5f; }
        public Vector3 center { get => m_Center; set => m_Center = value; }
        public Vector3 size { get => m_Extents * 2f; set => m_Extents = value * 0.5f; }
        public Vector3 extents { get => m_Extents; set => m_Extents = value; }
        public Vector3 min { get => m_Center - m_Extents; set => SetMinMax(value, max); }
        public Vector3 max { get => m_Center + m_Extents; set => SetMinMax(min, value); }
        public void SetMinMax(Vector3 min, Vector3 max) { m_Extents = (max - min) * 0.5f; m_Center = min + m_Extents; }
        public void Encapsulate(Vector3 point) => SetMinMax(Vector3.Min(min, point), Vector3.Max(max, point));
        public void Encapsulate(Bounds bounds) { Encapsulate(bounds.center - bounds.extents); Encapsulate(bounds.center + bounds.extents); }
        public void Expand(float amount) { amount *= 0.5f; m_Extents += new Vector3(amount, amount, amount); }
        public void Expand(Vector3 amount) => m_Extents += amount * 0.5f;
        public bool Contains(Vector3 p) => p.x >= min.x && p.x <= max.x && p.y >= min.y && p.y <= max.y && p.z >= min.z && p.z <= max.z;
        public bool Intersects(Bounds b) => min.x <= b.max.x && max.x >= b.min.x && min.y <= b.max.y && max.y >= b.min.y && min.z <= b.max.z && max.z >= b.min.z;
        public float SqrDistance(Vector3 point)
        {
            Vector3 d = point - ClosestPoint(point);
            return d.sqrMagnitude;
        }
        public Vector3 ClosestPoint(Vector3 point)
        {
            Vector3 lo = min, hi = max;
            return new Vector3(Mathf.Clamp(point.x, lo.x, hi.x), Mathf.Clamp(point.y, lo.y, hi.y), Mathf.Clamp(point.z, lo.z, hi.z));
        }
        public bool IntersectRay(Ray ray) => IntersectRay(ray, out _);
        public bool IntersectRay(Ray ray, out float distance)
        {
            // Slab test.
            float tmin = 0f, tmax = float.MaxValue;
            Vector3 lo = min, hi = max;
            for (int i = 0; i < 3; i++)
            {
                float o = ray.origin[i], d = ray.direction[i];
                if (Mathf.Abs(d) < 1E-8f) { if (o < lo[i] || o > hi[i]) { distance = 0f; return false; } continue; }
                float t1 = (lo[i] - o) / d, t2 = (hi[i] - o) / d;
                if (t1 > t2) { float s = t1; t1 = t2; t2 = s; }
                tmin = Mathf.Max(tmin, t1); tmax = Mathf.Min(tmax, t2);
                if (tmin > tmax) { distance = 0f; return false; }
            }
            distance = tmin;
            return true;
        }
        public static bool operator ==(Bounds a, Bounds b) => a.m_Center == b.m_Center && a.m_Extents == b.m_Extents;
        public static bool operator !=(Bounds a, Bounds b) => !(a == b);
        public bool Equals(Bounds o) => m_Center.Equals(o.m_Center) && m_Extents.Equals(o.m_Extents);
        public override bool Equals(object o) => o is Bounds b && Equals(b);
        public override int GetHashCode() => m_Center.GetHashCode() ^ (m_Extents.GetHashCode() << 2);
        public override string ToString() => $"Center: {m_Center}, Extents: {m_Extents}";
    }

    public struct Plane
    {
        public Vector3 normal;
        public float distance;
        public Plane(Vector3 inNormal, float d) { normal = inNormal.normalized; distance = d; }
        public Plane(Vector3 inNormal, Vector3 inPoint) { normal = inNormal.normalized; distance = -Vector3.Dot(normal, inPoint); }
        public Plane(Vector3 a, Vector3 b, Vector3 c) { normal = Vector3.Cross(b - a, c - a).normalized; distance = -Vector3.Dot(normal, a); }
        public float GetDistanceToPoint(Vector3 p) => Vector3.Dot(normal, p) + distance;
        public bool GetSide(Vector3 p) => GetDistanceToPoint(p) > 0f;
        public bool SameSide(Vector3 a, Vector3 b) => GetSide(a) == GetSide(b);
        public Vector3 ClosestPointOnPlane(Vector3 p) => p - normal * GetDistanceToPoint(p);
        public void Flip() { normal = -normal; distance = -distance; }
        public bool Raycast(Ray ray, out float enter)
        {
            float denom = Vector3.Dot(ray.direction, normal);
            float num = -Vector3.Dot(ray.origin, normal) - distance;
            if (Mathf.Abs(denom) < 1E-8f) { enter = 0f; return false; }
            enter = num / denom;
            return enter > 0f;
        }
    }

    public struct Color32 : IEquatable<Color32>
    {
        public byte r, g, b, a;
        public Color32(byte r, byte g, byte b, byte a) { this.r = r; this.g = g; this.b = b; this.a = a; }
        public static implicit operator Color32(Color c) => new Color32((byte)Mathf.RoundToInt(Mathf.Clamp01(c.r) * 255f), (byte)Mathf.RoundToInt(Mathf.Clamp01(c.g) * 255f), (byte)Mathf.RoundToInt(Mathf.Clamp01(c.b) * 255f), (byte)Mathf.RoundToInt(Mathf.Clamp01(c.a) * 255f));
        public static implicit operator Color(Color32 c) => new Color(c.r / 255f, c.g / 255f, c.b / 255f, c.a / 255f);
        public static Color32 Lerp(Color32 a, Color32 b, float t) => Color.Lerp(a, b, t);
        public bool Equals(Color32 o) => r == o.r && g == o.g && b == o.b && a == o.a;
        public override bool Equals(object o) => o is Color32 c && Equals(c);
        public override int GetHashCode() => HashCode.Combine(r, g, b, a);
        public override string ToString() => $"RGBA({r}, {g}, {b}, {a})";
    }

    public struct Matrix4x4 : IEquatable<Matrix4x4>
    {
        // Column-major like Unity: mRC = row R, column C.
        public float m00, m10, m20, m30, m01, m11, m21, m31, m02, m12, m22, m32, m03, m13, m23, m33;

        public float this[int row, int column]
        {
            get => this[row + column * 4];
            set => this[row + column * 4] = value;
        }
        public float this[int index]
        {
            get => index switch { 0 => m00, 1 => m10, 2 => m20, 3 => m30, 4 => m01, 5 => m11, 6 => m21, 7 => m31, 8 => m02, 9 => m12, 10 => m22, 11 => m32, 12 => m03, 13 => m13, 14 => m23, 15 => m33, _ => throw new IndexOutOfRangeException("Invalid matrix index!") };
            set
            {
                switch (index)
                {
                    case 0: m00 = value; break; case 1: m10 = value; break; case 2: m20 = value; break; case 3: m30 = value; break;
                    case 4: m01 = value; break; case 5: m11 = value; break; case 6: m21 = value; break; case 7: m31 = value; break;
                    case 8: m02 = value; break; case 9: m12 = value; break; case 10: m22 = value; break; case 11: m32 = value; break;
                    case 12: m03 = value; break; case 13: m13 = value; break; case 14: m23 = value; break; case 15: m33 = value; break;
                    default: throw new IndexOutOfRangeException("Invalid matrix index!");
                }
            }
        }

        public static Matrix4x4 identity => new Matrix4x4 { m00 = 1, m11 = 1, m22 = 1, m33 = 1 };
        public static Matrix4x4 zero => new Matrix4x4();

        public Vector4 GetColumn(int i) => new Vector4(this[0, i], this[1, i], this[2, i], this[3, i]);
        public Vector4 GetRow(int i) => new Vector4(this[i, 0], this[i, 1], this[i, 2], this[i, 3]);
        public void SetColumn(int i, Vector4 v) { this[0, i] = v.x; this[1, i] = v.y; this[2, i] = v.z; this[3, i] = v.w; }
        public void SetRow(int i, Vector4 v) { this[i, 0] = v.x; this[i, 1] = v.y; this[i, 2] = v.z; this[i, 3] = v.w; }

        public static Matrix4x4 TRS(Vector3 pos, Quaternion q, Vector3 s)
        {
            float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z, xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z, wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
            var m = identity;
            m.m00 = (1f - 2f * (yy + zz)) * s.x; m.m01 = (2f * (xy - wz)) * s.y; m.m02 = (2f * (xz + wy)) * s.z; m.m03 = pos.x;
            m.m10 = (2f * (xy + wz)) * s.x; m.m11 = (1f - 2f * (xx + zz)) * s.y; m.m12 = (2f * (yz - wx)) * s.z; m.m13 = pos.y;
            m.m20 = (2f * (xz - wy)) * s.x; m.m21 = (2f * (yz + wx)) * s.y; m.m22 = (1f - 2f * (xx + yy)) * s.z; m.m23 = pos.z;
            return m;
        }
        public static Matrix4x4 Translate(Vector3 v) { var m = identity; m.m03 = v.x; m.m13 = v.y; m.m23 = v.z; return m; }
        public static Matrix4x4 Scale(Vector3 v) { var m = identity; m.m00 = v.x; m.m11 = v.y; m.m22 = v.z; return m; }
        public static Matrix4x4 Rotate(Quaternion q) => TRS(Vector3.zero, q, Vector3.one);

        public static Matrix4x4 operator *(Matrix4x4 a, Matrix4x4 b)
        {
            var r = new Matrix4x4();
            for (int row = 0; row < 4; row++)
                for (int col = 0; col < 4; col++)
                    r[row, col] = a[row, 0] * b[0, col] + a[row, 1] * b[1, col] + a[row, 2] * b[2, col] + a[row, 3] * b[3, col];
            return r;
        }
        public static Vector4 operator *(Matrix4x4 m, Vector4 v) => new Vector4(
            m.m00 * v.x + m.m01 * v.y + m.m02 * v.z + m.m03 * v.w,
            m.m10 * v.x + m.m11 * v.y + m.m12 * v.z + m.m13 * v.w,
            m.m20 * v.x + m.m21 * v.y + m.m22 * v.z + m.m23 * v.w,
            m.m30 * v.x + m.m31 * v.y + m.m32 * v.z + m.m33 * v.w);

        public Vector3 MultiplyPoint(Vector3 p)
        {
            float x = m00 * p.x + m01 * p.y + m02 * p.z + m03;
            float y = m10 * p.x + m11 * p.y + m12 * p.z + m13;
            float z = m20 * p.x + m21 * p.y + m22 * p.z + m23;
            float w = m30 * p.x + m31 * p.y + m32 * p.z + m33;
            w = 1f / w;
            return new Vector3(x * w, y * w, z * w);
        }
        public Vector3 MultiplyPoint3x4(Vector3 p) => new Vector3(m00 * p.x + m01 * p.y + m02 * p.z + m03, m10 * p.x + m11 * p.y + m12 * p.z + m13, m20 * p.x + m21 * p.y + m22 * p.z + m23);
        public Vector3 MultiplyVector(Vector3 v) => new Vector3(m00 * v.x + m01 * v.y + m02 * v.z, m10 * v.x + m11 * v.y + m12 * v.z, m20 * v.x + m21 * v.y + m22 * v.z);

        public Matrix4x4 transpose { get { var r = new Matrix4x4(); for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) r[i, j] = this[j, i]; return r; } }
        public Vector3 GetPosition() => new Vector3(m03, m13, m23);
        public Vector3 lossyScale => new Vector3(new Vector3(m00, m10, m20).magnitude, new Vector3(m01, m11, m21).magnitude, new Vector3(m02, m12, m22).magnitude);
        public Quaternion rotation
        {
            get
            {
                Vector3 s = lossyScale;
                float r00 = m00 / s.x, r10 = m10 / s.x, r20 = m20 / s.x, r01 = m01 / s.y, r11 = m11 / s.y, r21 = m21 / s.y, r02 = m02 / s.z, r12 = m12 / s.z, r22 = m22 / s.z;
                float tr = r00 + r11 + r22;
                Quaternion q;
                if (tr > 0f) { float t = Mathf.Sqrt(tr + 1f) * 2f; q = new Quaternion((r21 - r12) / t, (r02 - r20) / t, (r10 - r01) / t, 0.25f * t); }
                else if (r00 > r11 && r00 > r22) { float t = Mathf.Sqrt(1f + r00 - r11 - r22) * 2f; q = new Quaternion(0.25f * t, (r01 + r10) / t, (r02 + r20) / t, (r21 - r12) / t); }
                else if (r11 > r22) { float t = Mathf.Sqrt(1f + r11 - r00 - r22) * 2f; q = new Quaternion((r01 + r10) / t, 0.25f * t, (r12 + r21) / t, (r02 - r20) / t); }
                else { float t = Mathf.Sqrt(1f + r22 - r00 - r11) * 2f; q = new Quaternion((r02 + r20) / t, (r12 + r21) / t, 0.25f * t, (r10 - r01) / t); }
                return q;
            }
        }

        public float determinant
        {
            get
            {
                float a = m00 * (m11 * (m22 * m33 - m23 * m32) - m12 * (m21 * m33 - m23 * m31) + m13 * (m21 * m32 - m22 * m31));
                float b = m01 * (m10 * (m22 * m33 - m23 * m32) - m12 * (m20 * m33 - m23 * m30) + m13 * (m20 * m32 - m22 * m30));
                float c = m02 * (m10 * (m21 * m33 - m23 * m31) - m11 * (m20 * m33 - m23 * m30) + m13 * (m20 * m31 - m21 * m30));
                float d = m03 * (m10 * (m21 * m32 - m22 * m31) - m11 * (m20 * m32 - m22 * m30) + m12 * (m20 * m31 - m21 * m30));
                return a - b + c - d;
            }
        }
        public bool isIdentity => Equals(identity);

        public Matrix4x4 inverse
        {
            get
            {
                // Gauss-Jordan elimination with partial pivoting.
                var a = new double[4, 8];
                for (int i = 0; i < 4; i++) { for (int j = 0; j < 4; j++) a[i, j] = this[i, j]; a[i, 4 + i] = 1.0; }
                for (int c = 0; c < 4; c++)
                {
                    int p = c;
                    for (int r = c + 1; r < 4; r++) if (Math.Abs(a[r, c]) > Math.Abs(a[p, c])) p = r;
                    if (Math.Abs(a[p, c]) < 1e-12) return zero;
                    if (p != c) for (int j = 0; j < 8; j++) { double t = a[c, j]; a[c, j] = a[p, j]; a[p, j] = t; }
                    double inv = 1.0 / a[c, c];
                    for (int j = 0; j < 8; j++) a[c, j] *= inv;
                    for (int r = 0; r < 4; r++)
                    {
                        if (r == c) continue;
                        double f = a[r, c];
                        if (f == 0) continue;
                        for (int j = 0; j < 8; j++) a[r, j] -= f * a[c, j];
                    }
                }
                var m = new Matrix4x4();
                for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) m[i, j] = (float)a[i, 4 + j];
                return m;
            }
        }
        public static Matrix4x4 Inverse(Matrix4x4 m) => m.inverse;
        public static Matrix4x4 Transpose(Matrix4x4 m) => m.transpose;

        public static Matrix4x4 Ortho(float left, float right, float bottom, float top, float zNear, float zFar)
        {
            var m = identity;
            m.m00 = 2f / (right - left); m.m03 = -(right + left) / (right - left);
            m.m11 = 2f / (top - bottom); m.m13 = -(top + bottom) / (top - bottom);
            m.m22 = -2f / (zFar - zNear); m.m23 = -(zFar + zNear) / (zFar - zNear);
            return m;
        }
        public static Matrix4x4 Perspective(float fov, float aspect, float zNear, float zFar)
        {
            float f = 1f / Mathf.Tan(fov * Mathf.Deg2Rad * 0.5f);
            var m = zero;
            m.m00 = f / aspect; m.m11 = f; m.m22 = -(zFar + zNear) / (zFar - zNear); m.m23 = -(2f * zFar * zNear) / (zFar - zNear); m.m32 = -1f;
            return m;
        }

        public bool Equals(Matrix4x4 o) { for (int i = 0; i < 16; i++) if (this[i] != o[i]) return false; return true; }
        public override bool Equals(object o) => o is Matrix4x4 m && Equals(m);
        public override int GetHashCode() => HashCode.Combine(m00, m11, m22, m33, m03, m13, m23);
        public static bool operator ==(Matrix4x4 a, Matrix4x4 b) => a.Equals(b);
        public static bool operator !=(Matrix4x4 a, Matrix4x4 b) => !a.Equals(b);
    }

    [Serializable]
    public struct Keyframe
    {
        public float time, value, inTangent, outTangent;
        public int weightedMode;
        public float inWeight, outweigh;
        public Keyframe(float time, float value) { this.time = time; this.value = value; inTangent = 0f; outTangent = 0f; weightedMode = 0; inWeight = 0f; outweigh = 0f; }
        public Keyframe(float time, float value, float inTangent, float outTangent) { this.time = time; this.value = value; this.inTangent = inTangent; this.outTangent = outTangent; weightedMode = 0; inWeight = 0f; outweigh = 0f; }
    }

    public enum WrapMode { Once = 1, Loop = 2, PingPong = 4, Default = 0, ClampForever = 8, Clamp = 1 }

    // A curve of keyframes with cubic Hermite interpolation between them, like Unity's.
    [Serializable]
    public class AnimationCurve
    {
        public Keyframe[] keys { get; set; } = new Keyframe[0];
        public WrapMode preWrapMode = WrapMode.ClampForever, postWrapMode = WrapMode.ClampForever;
        public AnimationCurve() { }
        public AnimationCurve(params Keyframe[] keys) { this.keys = (Keyframe[])keys.Clone(); Array.Sort(this.keys, (a, b) => a.time.CompareTo(b.time)); }
        public Keyframe[] Keys { get => keys; set => keys = value; }
        public int length => keys.Length;
        public Keyframe this[int index] => keys[index];

        public int AddKey(float time, float value) => AddKey(new Keyframe(time, value));
        public int AddKey(Keyframe key)
        {
            int i = 0;
            while (i < keys.Length && keys[i].time < key.time) i++;
            if (i < keys.Length && keys[i].time == key.time) return -1;
            var n = new Keyframe[keys.Length + 1];
            Array.Copy(keys, 0, n, 0, i); n[i] = key; Array.Copy(keys, i, n, i + 1, keys.Length - i);
            keys = n;
            return i;
        }
        public void RemoveKey(int index) { var l = new System.Collections.Generic.List<Keyframe>(keys); l.RemoveAt(index); keys = l.ToArray(); }
        public int MoveKey(int index, Keyframe key) { keys[index] = key; return index; }
        public void SmoothTangents(int index, float weight)
        {
            if (index <= 0 || index >= keys.Length - 1) { var k0 = keys[index]; k0.inTangent = 0; k0.outTangent = 0; keys[index] = k0; return; }
            var k = keys[index];
            float t = (keys[index + 1].value - keys[index - 1].value) / (keys[index + 1].time - keys[index - 1].time);
            k.inTangent = t; k.outTangent = t; keys[index] = k;
        }

        float Wrap(float t, WrapMode mode, float t0, float t1)
        {
            float len = t1 - t0;
            if (len <= 0f) return t0;
            switch (mode)
            {
                case WrapMode.Loop: return t0 + Mathf.Repeat(t - t0, len);
                case WrapMode.PingPong: return t0 + Mathf.PingPong(t - t0, len);
                default: return Mathf.Clamp(t, t0, t1);
            }
        }

        public float Evaluate(float time)
        {
            int n = keys.Length;
            if (n == 0) return 0f;
            if (n == 1) return keys[0].value;
            float t0 = keys[0].time, t1 = keys[n - 1].time;
            if (time < t0) time = Wrap(time, preWrapMode, t0, t1);
            else if (time > t1) time = Wrap(time, postWrapMode, t0, t1);
            if (time <= t0) return keys[0].value;
            if (time >= t1) return keys[n - 1].value;
            int i = 0;
            while (i < n - 2 && time > keys[i + 1].time) i++;
            Keyframe a = keys[i], b = keys[i + 1];
            float dt = b.time - a.time;
            if (dt <= 0f) return b.value;
            float u = (time - a.time) / dt;
            if (float.IsInfinity(a.outTangent) || float.IsInfinity(b.inTangent)) return a.value; // Stepped.
            float u2 = u * u, u3 = u2 * u;
            return (2f * u3 - 3f * u2 + 1f) * a.value + (u3 - 2f * u2 + u) * a.outTangent * dt + (-2f * u3 + 3f * u2) * b.value + (u3 - u2) * b.inTangent * dt;
        }

        public static AnimationCurve Linear(float timeStart, float valueStart, float timeEnd, float valueEnd)
        {
            float tan = (valueEnd - valueStart) / (timeEnd - timeStart);
            return new AnimationCurve(new Keyframe(timeStart, valueStart, 0f, tan), new Keyframe(timeEnd, valueEnd, tan, 0f));
        }
        public static AnimationCurve EaseInOut(float timeStart, float valueStart, float timeEnd, float valueEnd) =>
            new AnimationCurve(new Keyframe(timeStart, valueStart, 0f, 0f), new Keyframe(timeEnd, valueEnd, 0f, 0f));
        public static AnimationCurve Constant(float timeStart, float timeEnd, float value) =>
            new AnimationCurve(new Keyframe(timeStart, value, 0f, 0f), new Keyframe(timeEnd, value, 0f, 0f));
    }

    [Serializable] public struct GradientColorKey { public Color color; public float time; public GradientColorKey(Color col, float time) { color = col; this.time = time; } }
    [Serializable] public struct GradientAlphaKey { public float alpha; public float time; public GradientAlphaKey(float alpha, float time) { this.alpha = alpha; this.time = time; } }
    public enum GradientMode { Blend, Fixed }

    [Serializable]
    public class Gradient
    {
        public GradientColorKey[] colorKeys = { new GradientColorKey(Color.white, 0f), new GradientColorKey(Color.white, 1f) };
        public GradientAlphaKey[] alphaKeys = { new GradientAlphaKey(1f, 0f), new GradientAlphaKey(1f, 1f) };
        public GradientMode mode = GradientMode.Blend;
        public void SetKeys(GradientColorKey[] colors, GradientAlphaKey[] alphas) { colorKeys = colors; alphaKeys = alphas; }
        public Color Evaluate(float time)
        {
            time = Mathf.Clamp01(time);
            Color c = Color.white;
            if (colorKeys.Length > 0)
            {
                var ks = (GradientColorKey[])colorKeys.Clone(); Array.Sort(ks, (a, b) => a.time.CompareTo(b.time));
                c = ks[0].color;
                if (time >= ks[ks.Length - 1].time) c = ks[ks.Length - 1].color;
                else for (int i = 0; i < ks.Length - 1; i++)
                        if (time >= ks[i].time && time <= ks[i + 1].time)
                        {
                            float span = ks[i + 1].time - ks[i].time;
                            c = mode == GradientMode.Fixed ? ks[i + 1].color : Color.Lerp(ks[i].color, ks[i + 1].color, span > 0f ? (time - ks[i].time) / span : 0f);
                            break;
                        }
            }
            float a = 1f;
            if (alphaKeys.Length > 0)
            {
                var ks = (GradientAlphaKey[])alphaKeys.Clone(); Array.Sort(ks, (x, y) => x.time.CompareTo(y.time));
                a = ks[0].alpha;
                if (time >= ks[ks.Length - 1].time) a = ks[ks.Length - 1].alpha;
                else for (int i = 0; i < ks.Length - 1; i++)
                        if (time >= ks[i].time && time <= ks[i + 1].time)
                        {
                            float span = ks[i + 1].time - ks[i].time;
                            a = mode == GradientMode.Fixed ? ks[i + 1].alpha : Mathf.Lerp(ks[i].alpha, ks[i + 1].alpha, span > 0f ? (time - ks[i].time) / span : 0f);
                            break;
                        }
            }
            c.a = a;
            return c;
        }
    }
}
