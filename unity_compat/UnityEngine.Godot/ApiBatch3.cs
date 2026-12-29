// API pieces that big Unity projects use and the first rounds did not cover: attribute namespaces of newer Unity versions,
// AudioMixer types, EventTrigger and UI Navigation, and a state-keeping Tilemap. Nothing here copies Unity code; the members
// follow Unity's public documentation.
using System;
using System.Collections.Generic;
using System.Linq;
using UnityEngine.EventSystems;

namespace Unity.Scripting.LifecycleAttributes
{
    // Marks plain methods of a class for the engine's life cycle calls (Unity 6.x). The compatibility layer runs MonoBehaviour
    // methods by name, so these only need to exist for scripts that carry them.
    [AttributeUsage(AttributeTargets.Method)] public sealed class AwakeAttribute : Attribute { }
    [AttributeUsage(AttributeTargets.Method)] public sealed class OnEnableAttribute : Attribute { }
    [AttributeUsage(AttributeTargets.Method)] public sealed class OnDisableAttribute : Attribute { }
    [AttributeUsage(AttributeTargets.Method)] public sealed class StartAttribute : Attribute { }
    [AttributeUsage(AttributeTargets.Method)] public sealed class UpdateAttribute : Attribute { }
    [AttributeUsage(AttributeTargets.Method)] public sealed class FixedUpdateAttribute : Attribute { }
    [AttributeUsage(AttributeTargets.Method)] public sealed class LateUpdateAttribute : Attribute { }
    [AttributeUsage(AttributeTargets.Method)] public sealed class OnDestroyAttribute : Attribute { }
}

namespace UnityEngine.Scripting.APIUpdating
{
    [AttributeUsage(AttributeTargets.All, AllowMultiple = true, Inherited = false)]
    public sealed class MovedFromAttribute : Attribute
    {
        public MovedFromAttribute(bool autoUpdateAPI) { }
        public MovedFromAttribute(string sourceNamespace) { }
        public MovedFromAttribute(bool autoUpdateAPI, string sourceNamespace = null, string sourceAssembly = null, string sourceClassName = null) { }
        public MovedFromAttribute(string sourceNamespace, bool isInDifferentAssembly) { }
    }
}

namespace UnityEngine.Audio
{
    public class AudioMixerGroup : Object { }
    public class AudioMixerSnapshot : Object
    {
        public AudioMixer audioMixer { get; internal set; }
        public void TransitionTo(float timeToReach) { }
    }
    public class AudioMixer : Object
    {
        readonly Dictionary<string, float> parameters = new Dictionary<string, float>();
        public AudioMixerGroup outputAudioMixerGroup { get; set; }
        internal Godot.Collections.Dictionary exposed; // Parameter name -> "Bus/property" from the imported mixer.
        public bool SetFloat(string name, float value)
        {
            parameters[name] = value;
            if (exposed != null && exposed.ContainsKey(name))
            {
                var parts = ((string)exposed[name]).Split('/');
                int bus = Godot.AudioServer.GetBusIndex(parts[0]);
                if (bus >= 0 && parts.Length == 2 && parts[1] == "volume_db") Godot.AudioServer.SetBusVolumeDb(bus, value);
            }
            return true;
        }
        public bool GetFloat(string name, out float value) => parameters.TryGetValue(name, out value);
        public bool ClearFloat(string name) => parameters.Remove(name);
        public AudioMixerGroup[] FindMatchingGroups(string subPath) => new[] { new AudioMixerGroup { name = subPath } };
        public AudioMixerSnapshot FindSnapshot(string name) => new AudioMixerSnapshot { name = name, audioMixer = this };
        public void TransitionToSnapshots(AudioMixerSnapshot[] snapshots, float[] weights, float timeToReach) { }
        public bool updateMode { get; set; }
    }
}

namespace UnityEngine.EventSystems
{
    public enum EventTriggerType
    {
        PointerEnter, PointerExit, PointerDown, PointerUp, PointerClick, Drag, Drop, Scroll, UpdateSelected, Select, Deselect,
        Move, InitializePotentialDrag, BeginDrag, EndDrag, Submit, Cancel,
    }

    // Component that turns events into UnityEvents. Entries are added in the Inspector or by scripts.
    public class EventTrigger : MonoBehaviour, IPointerEnterHandler, IPointerExitHandler, IPointerDownHandler, IPointerUpHandler,
        IPointerClickHandler, IScrollHandler, ISelectHandler, IDeselectHandler, ISubmitHandler, ICancelHandler,
        IBeginDragHandler, IDragHandler, IEndDragHandler, IDropHandler
    {
        [Serializable] public class TriggerEvent : UnityEngine.Events.UnityEvent<BaseEventData> { }
        [Serializable] public class Entry
        {
            public EventTriggerType eventID = EventTriggerType.PointerClick;
            public TriggerEvent callback = new TriggerEvent();
        }
        public List<Entry> triggers { get; set; } = new List<Entry>();

        void Execute(EventTriggerType id, BaseEventData data)
        {
            foreach (var t in triggers.ToList()) if (t.eventID == id) t.callback?.Invoke(data);
        }
        public virtual void OnPointerEnter(PointerEventData e) => Execute(EventTriggerType.PointerEnter, e);
        public virtual void OnPointerExit(PointerEventData e) => Execute(EventTriggerType.PointerExit, e);
        public virtual void OnPointerDown(PointerEventData e) => Execute(EventTriggerType.PointerDown, e);
        public virtual void OnPointerUp(PointerEventData e) => Execute(EventTriggerType.PointerUp, e);
        public virtual void OnPointerClick(PointerEventData e) => Execute(EventTriggerType.PointerClick, e);
        public virtual void OnScroll(PointerEventData e) => Execute(EventTriggerType.Scroll, e);
        public virtual void OnSelect(BaseEventData e) => Execute(EventTriggerType.Select, e);
        public virtual void OnDeselect(BaseEventData e) => Execute(EventTriggerType.Deselect, e);
        public virtual void OnSubmit(BaseEventData e) => Execute(EventTriggerType.Submit, e);
        public virtual void OnCancel(BaseEventData e) => Execute(EventTriggerType.Cancel, e);
        public virtual void OnBeginDrag(PointerEventData e) => Execute(EventTriggerType.BeginDrag, e);
        public virtual void OnDrag(PointerEventData e) => Execute(EventTriggerType.Drag, e);
        public virtual void OnEndDrag(PointerEventData e) => Execute(EventTriggerType.EndDrag, e);
        public virtual void OnDrop(PointerEventData e) => Execute(EventTriggerType.Drop, e);
    }
}

namespace UnityEngine.UI
{
    public struct Navigation : IEquatable<Navigation>
    {
        [Flags] public enum Mode { None = 0, Horizontal = 1, Vertical = 2, Automatic = 3, Explicit = 4 }
        public Mode mode;
        public bool wrapAround;
        public Selectable selectOnUp, selectOnDown, selectOnLeft, selectOnRight;
        public static Navigation defaultNavigation => new Navigation { mode = Mode.Automatic };
        public bool Equals(Navigation o) => mode == o.mode && wrapAround == o.wrapAround && selectOnUp == o.selectOnUp && selectOnDown == o.selectOnDown && selectOnLeft == o.selectOnLeft && selectOnRight == o.selectOnRight;
    }
}

namespace UnityEngine
{
    public struct BoundsInt : IEquatable<BoundsInt>
    {
        public Vector3Int position, size;
        public BoundsInt(Vector3Int position, Vector3Int size) { this.position = position; this.size = size; }
        public BoundsInt(int xMin, int yMin, int zMin, int sizeX, int sizeY, int sizeZ) { position = new Vector3Int(xMin, yMin, zMin); size = new Vector3Int(sizeX, sizeY, sizeZ); }
        public Vector3Int min => position;
        public Vector3Int max => new Vector3Int(position.x + size.x, position.y + size.y, position.z + size.z);
        public int xMin => position.x; public int yMin => position.y; public int zMin => position.z;
        public int xMax => position.x + size.x; public int yMax => position.y + size.y; public int zMax => position.z + size.z;
        public bool Contains(Vector3Int p) => p.x >= xMin && p.y >= yMin && p.z >= zMin && p.x < xMax && p.y < yMax && p.z < zMax;
        public bool Equals(BoundsInt o) => position.Equals(o.position) && size.Equals(o.size);
        public override bool Equals(object o) => o is BoundsInt b && Equals(b);
        public override int GetHashCode() => position.GetHashCode() ^ (size.GetHashCode() << 2);
    }
}

namespace UnityEngine.Tilemaps
{
    public class TileBase : ScriptableObject
    {
        public virtual void RefreshTile(Vector3Int position, ITilemap tilemap) { }
        public virtual void GetTileData(Vector3Int position, ITilemap tilemap, ref TileData tileData) { }
        public virtual bool GetTileAnimationData(Vector3Int position, ITilemap tilemap, ref TileAnimationData tileAnimationData) => false;
        public virtual bool StartUp(Vector3Int position, ITilemap tilemap, GameObject go) => false;
    }
    public class Tile : TileBase
    {
        public enum ColliderType { None, Sprite, Grid }
        public Sprite sprite { get; set; }
        public Color color { get; set; } = Color.white;
        public Matrix4x4 transform { get; set; } = Matrix4x4.identity;
        public GameObject gameObject { get; set; }
        public TileFlags flags { get; set; } = TileFlags.LockColor;
        public ColliderType colliderType { get; set; } = ColliderType.Sprite;
        public override void GetTileData(Vector3Int position, ITilemap tilemap, ref TileData tileData)
        {
            tileData.sprite = sprite; tileData.color = color; tileData.transform = transform; tileData.gameObject = gameObject; tileData.flags = flags; tileData.colliderType = colliderType;
        }
    }

    // Keeps the cells that scripts set. When the object is a Godot TileMapLayer a cleared cell is erased there as well.
    public class Tilemap : Component
    {
        readonly Dictionary<Vector3Int, TileBase> cells = new Dictionary<Vector3Int, TileBase>();
        Godot.TileMapLayer Layer => gameObject.Node as Godot.TileMapLayer;
        [System.Runtime.CompilerServices.ModuleInitializer]
        internal static void Register() => GameObject.RegisterBuiltin(typeof(Tilemap), go => go.Node is Godot.TileMapLayer ? new Tilemap() : null);
        public Color color { get; set; } = Color.white;
        public Vector3 tileAnchor { get; set; } = new Vector3(0.5f, 0.5f, 0);
        public Vector3Int origin => cellBounds.min;
        public Vector3Int size => cellBounds.size;
        public BoundsInt cellBounds
        {
            get
            {
                if (cells.Count == 0) return new BoundsInt(Vector3Int.zero, Vector3Int.zero);
                int minX = cells.Keys.Min(c => c.x), minY = cells.Keys.Min(c => c.y), maxX = cells.Keys.Max(c => c.x), maxY = cells.Keys.Max(c => c.y);
                return new BoundsInt(new Vector3Int(minX, minY, 0), new Vector3Int(maxX - minX + 1, maxY - minY + 1, 1));
            }
        }
        public TileBase GetTile(Vector3Int position) => cells.TryGetValue(position, out var t) ? t : null;
        public T GetTile<T>(Vector3Int position) where T : TileBase => GetTile(position) as T;
        public bool HasTile(Vector3Int position) => cells.ContainsKey(position);
        public void SetTile(Vector3Int position, TileBase tile)
        {
            if (tile == null) { cells.Remove(position); Layer?.EraseCell(new Godot.Vector2I(position.x, -position.y)); }
            else cells[position] = tile;
        }
        public void SetTiles(Vector3Int[] positions, TileBase[] tiles) { for (int i = 0; i < positions.Length && i < tiles.Length; i++) SetTile(positions[i], tiles[i]); }
        public void ClearAllTiles() { cells.Clear(); Layer?.Clear(); }
        public void RefreshAllTiles() { }
        public void RefreshTile(Vector3Int position) { }
        public void CompressBounds() { }
        public int GetUsedTilesCount() => cells.Count;
        public Vector3Int WorldToCell(Vector3 world) => new Vector3Int(Mathf.FloorToInt(world.x), Mathf.FloorToInt(world.y), 0);
        public Vector3 CellToWorld(Vector3Int cell) => new Vector3(cell.x, cell.y, 0);
        public Vector3 GetCellCenterWorld(Vector3Int cell) => new Vector3(cell.x + 0.5f, cell.y + 0.5f, 0);
    }
}
