using System.Collections.Concurrent;
using System.Threading;

#nullable enable

namespace Godot
{
    /// <summary>
    /// Keeps one <see cref="StringName"/> / <see cref="NodePath"/> per string for the implicit
    /// conversions from <see cref="string"/>. Code like <c>Input.IsActionPressed("jump")</c> or
    /// <c>GetNode("Player/Sprite")</c> would otherwise create a new wrapper on every call: an object with a
    /// finalizer, a weak reference and an entry in <see cref="DisposablesTracker"/>, which is garbage
    /// for the .NET collector. Explicit constructors (<c>new StringName("x")</c>) are not cached.
    /// </summary>
    /// <remarks>
    /// Cached wrappers ignore <c>Dispose()</c> while the game runs, because other code may hold the same instance.
    /// They are disposed when Godot shuts down. Only short strings are cached, and only a limited number,
    /// so strings that are built at run time cannot fill the cache.
    /// </remarks>
    internal static class SharedNameCache
    {
        private const int MaxEntries = 4096;
        private const int MaxLength = 64;

        private static readonly ConcurrentDictionary<string, StringName> _stringNames = new();
        private static readonly ConcurrentDictionary<string, NodePath> _nodePaths = new();
        private static int _stringNameCount;
        private static int _nodePathCount;

        public static StringName GetStringName(string from)
        {
            if (string.IsNullOrEmpty(from) || from.Length > MaxLength)
                return new StringName(from);

            if (_stringNames.TryGetValue(from, out StringName? cached))
                return cached;

            if (Volatile.Read(ref _stringNameCount) >= MaxEntries)
                return new StringName(from);

            var created = new StringName(from);
            created.MarkShared();
            StringName winner = _stringNames.GetOrAdd(from, created);
            if (ReferenceEquals(winner, created))
                Interlocked.Increment(ref _stringNameCount);
            else
                created.DisposeShared(); // Lost a race with another thread.
            return winner;
        }

        public static NodePath GetNodePath(string from)
        {
            if (string.IsNullOrEmpty(from) || from.Length > MaxLength)
                return new NodePath(from);

            if (_nodePaths.TryGetValue(from, out NodePath? cached))
                return cached;

            if (Volatile.Read(ref _nodePathCount) >= MaxEntries)
                return new NodePath(from);

            var created = new NodePath(from);
            created.MarkShared();
            NodePath winner = _nodePaths.GetOrAdd(from, created);
            if (ReferenceEquals(winner, created))
                Interlocked.Increment(ref _nodePathCount);
            else
                created.DisposeShared();
            return winner;
        }
    }
}
