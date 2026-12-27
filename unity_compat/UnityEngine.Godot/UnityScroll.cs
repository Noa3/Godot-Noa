using System;
using System.Collections.Generic;
using UnityEngine.Events;

namespace UnityEngine.UI
{
	sealed partial class WheelCatcher : Godot.Node
	{
		public override void _Input(Godot.InputEvent e)
		{
			if (e is Godot.InputEventMouseButton mb && mb.Pressed)
			{
				if (mb.ButtonIndex == Godot.MouseButton.WheelUp) UnityScroll.wheel += mb.Factor > 0 ? mb.Factor : 1f;
				else if (mb.ButtonIndex == Godot.MouseButton.WheelDown) UnityScroll.wheel -= mb.Factor > 0 ? mb.Factor : 1f;
			}
		}
	}
	// Unity's ScrollRect, Scrollbar and Dropdown on top of the Controls made by the importer. The scrolling follows the
	// documented behavior: drag with a threshold, wheel with sensitivity, inertia with a deceleration rate, elastic bounds
	// that pull the content back with SmoothDamp, clamped bounds, and scrollbars that follow (and drive) the content.
	internal static class UnityScroll
	{
		internal static readonly List<ScrollRect> rects = new List<ScrollRect>();
		internal static readonly List<Scrollbar> bars = new List<Scrollbar>();
		static WheelCatcher catcher;
		internal static float wheel; // Notches since the last tick; positive = wheel up.

		static void EnsureCatcher()
		{
			if (catcher != null && Godot.GodotObject.IsInstanceValid(catcher)) return;
			catcher = new WheelCatcher { Name = "UnityScrollWheel" };
			UnityRuntime.Tree.Root.CallDeferred(Godot.Node.MethodName.AddChild, catcher);
		}

		internal static bool Inside(Godot.Control c, Godot.Vector2 mouse)
		{
			if (c == null || !c.IsVisibleInTree()) return false;
			var local = c.GetGlobalTransformWithCanvas().AffineInverse() * mouse;
			return new Godot.Rect2(Godot.Vector2.Zero, c.Size).HasPoint(local);
		}

		internal static float CanvasScale(Godot.Control c)
		{
			float s = c.GetGlobalTransformWithCanvas().BasisXform(Godot.Vector2.Right).Length();
			return s > 0.0001f ? s : 1f;
		}

		internal static Godot.Control Find(Godot.Node from, Godot.Collections.Dictionary info, string key)
		{
			if (info == null || !info.ContainsKey(key)) return null;
			var path = (string)info[key];
			return string.IsNullOrEmpty(path) ? null : from.GetNodeOrNull(path) as Godot.Control;
		}

		internal static T Component<T>(Godot.Node n) where T : class => n == null ? null : GameObject.FromNode(n)?.GetComponent<T>();

		[System.Runtime.CompilerServices.ModuleInitializer]
		internal static void Register()
		{
			GameObject.RegisterBuiltin(typeof(ScrollRect), go => go.node is Godot.Control && Has(go.node, "Scroll") ? new ScrollRect() : null);
			GameObject.RegisterBuiltin(typeof(Scrollbar), go => go.node is Godot.Control && Has(go.node, "Scrollbar") ? new Scrollbar() : null);
			GameObject.RegisterBuiltin(typeof(Dropdown), go => go.node is Godot.OptionButton ? new Dropdown() : null);
			GameObject.RegisterBuiltin(typeof(TMPro.TMP_Dropdown), go => go.node is Godot.OptionButton ? new TMPro.TMP_Dropdown() : null);
		}

		internal static bool Has(Godot.Node n, string key) => n.HasMeta("unity_ui") && ((Godot.Collections.Dictionary)n.GetMeta("unity_ui")).ContainsKey(key);
		internal static Godot.Collections.Dictionary Part(Godot.Node n, string key) => ((Godot.Collections.Dictionary)n.GetMeta("unity_ui"))[key].AsGodotDictionary();

		// Called by UnityUI.Wire for nodes with the scroll related parts of "unity_ui".
		internal static void Wire(Godot.Control node, GameObject go)
		{
			if (Has(node, "Scrollbar"))
			{
				var bar = go.GetComponent<Scrollbar>();
				if (bar != null) { bar.Setup(Part(node, "Scrollbar")); if (!bars.Contains(bar)) bars.Add(bar); node.TreeExited += () => bars.Remove(bar); }
			}
			if (Has(node, "Scroll"))
			{
				var sr = go.GetComponent<ScrollRect>();
				if (sr != null) { sr.Setup(Part(node, "Scroll")); if (!rects.Contains(sr)) rects.Add(sr); node.TreeExited += () => rects.Remove(sr); }
			}
			if (node is Godot.OptionButton ob && Has(node, "Dropdown"))
			{
				var info = Part(node, "Dropdown");
				var legacy = go.GetComponent<Dropdown>();
				var tmp = go.GetComponent<TMPro.TMP_Dropdown>();
				legacy?.Setup(info);
				tmp?.Setup(info);
				ob.ItemSelected += i => { legacy?.Selected((int)i); tmp?.Selected((int)i); };
			}
			if (rects.Count + bars.Count > 0) EnsureCatcher();
		}

		// True while the pointer is held after a drag past Unity's threshold: the release must not click (Unity cancels it).
		internal static bool DragPastThreshold()
		{
			foreach (var r in rects) if (r.DragPending) return true;
			return false;
		}

		// Once per frame, after layout: scrollbars first (they may start a drag), then the scroll rects.
		internal static void Tick()
		{
			if (rects.Count == 0 && bars.Count == 0) { wheel = 0; return; }
			float dt = Time.unscaledDeltaTime;
			foreach (var b in bars.ToArray()) b.Tick();
			foreach (var r in rects.ToArray()) r.Tick(dt);
			wheel = 0;
			ScrollRect.wasDown = Godot.Input.IsMouseButtonPressed(Godot.MouseButton.Left);
		}
	}

	public class ScrollRect : Behaviour
	{
		public enum MovementType { Unrestricted, Elastic, Clamped }
		public enum ScrollbarVisibility { Permanent, AutoHide, AutoHideAndExpandViewport }
		public class ScrollRectEvent : UnityEvent<Vector2> { }

		public ScrollRectEvent onValueChanged { get; } = new ScrollRectEvent();
		public bool horizontal { get; set; } = true;
		public bool vertical { get; set; } = true;
		public MovementType movementType { get; set; } = MovementType.Elastic;
		public float elasticity { get; set; } = 0.1f;
		public bool inertia { get; set; } = true;
		public float decelerationRate { get; set; } = 0.135f;
		public float scrollSensitivity { get; set; } = 1f;
		public ScrollbarVisibility horizontalScrollbarVisibility { get; set; }
		public ScrollbarVisibility verticalScrollbarVisibility { get; set; }

		Godot.Collections.Dictionary info;
		Godot.Control contentC, viewportC, hBarC, vBarC;
		Scrollbar hBar, vBar;
		bool resolved, dragging, pressed, syncing;
		internal static bool wasDown;
		float vx, vy; // Content velocity in canvas px/s, y down.
		Godot.Vector2 pressMouse, startPos;
		Godot.Vector2 lastNormalized = new Godot.Vector2(-1, -1);
		Godot.Collections.Array calls;

		Godot.Control Node => gameObject.node as Godot.Control;

		public RectTransform content
		{
			get { Resolve(); return contentC == null ? null : GameObject.FromNode(contentC)?.transform as RectTransform; }
			set { contentC = value?.gameObject.node as Godot.Control; }
		}
		public RectTransform viewport
		{
			get { Resolve(); return viewportC == null ? null : GameObject.FromNode(viewportC)?.transform as RectTransform; }
			set { viewportC = value?.gameObject.node as Godot.Control; }
		}
		public Scrollbar horizontalScrollbar { get { Resolve(); return hBar; } set { hBar = value; hBarC = value?.gameObject.node as Godot.Control; Hook(hBar, 0); } }
		public Scrollbar verticalScrollbar { get { Resolve(); return vBar; } set { vBar = value; vBarC = value?.gameObject.node as Godot.Control; Hook(vBar, 1); } }

		public Vector2 velocity
		{
			get => new Vector2(vx, -vy);
			set { vx = value.x; vy = -value.y; }
		}

		public void StopMovement() { vx = vy = 0; }

		public Vector2 normalizedPosition
		{
			get => new Vector2(horizontalNormalizedPosition, verticalNormalizedPosition);
			set { horizontalNormalizedPosition = value.x; verticalNormalizedPosition = value.y; }
		}

		public float horizontalNormalizedPosition
		{
			get { Resolve(); return Norm(0); }
			set { SetNormalized(0, value); }
		}

		public float verticalNormalizedPosition
		{
			get { Resolve(); return Norm(1); }
			set { SetNormalized(1, value); }
		}

		// Content and view sizes in parent space.
		float ViewSize(int axis) => axis == 0 ? (viewportC ?? Node).Size.X : (viewportC ?? Node).Size.Y;
		float ContentSize(int axis) => contentC == null ? 0 : (axis == 0 ? contentC.Size.X : contentC.Size.Y);
		float Pos(int axis) => contentC == null ? 0 : (axis == 0 ? contentC.Position.X : contentC.Position.Y);

		void Limits(int axis, out float lo, out float hi)
		{
			float v = ViewSize(axis), s = ContentSize(axis);
			lo = s > v ? v - s : 0f;
			hi = 0f;
		}

		// 0 = content start (left / top for the scrolled direction) as Unity's normalized position: x 0 = left, y 1 = top.
		float Norm(int axis)
		{
			if (contentC == null) return 0;
			float v = ViewSize(axis), s = ContentSize(axis);
			if (s <= v + 0.01f) return axis == 0 ? 0f : 0f;
			float p = Pos(axis);
			return axis == 0 ? Mathf.Clamp01(-p / (s - v)) : Mathf.Clamp01(1f + p / (s - v));
		}

		void SetNormalized(int axis, float value)
		{
			Resolve();
			if (contentC == null) return;
			float v = ViewSize(axis), s = ContentSize(axis);
			if (s <= v + 0.01f) return;
			float target = axis == 0 ? -value * (s - v) : (value - 1f) * (s - v);
			SetPos(axis, target);
			if (axis == 0) vx = 0; else vy = 0;
			Report();
		}

		void SetPos(int axis, float value)
		{
			var p = contentC.Position;
			if (axis == 0) p.X = value; else p.Y = value;
			contentC.Position = p;
		}

		internal void Setup(Godot.Collections.Dictionary i)
		{
			info = i;
			horizontal = Flag("horizontal", true);
			vertical = Flag("vertical", true);
			movementType = (MovementType)Num("movement_type", 1);
			inertia = Flag("inertia", true);
			decelerationRate = Num("deceleration_rate", 0.135f);
			scrollSensitivity = Num("sensitivity", 1f);
			elasticity = Num("elasticity", 0.1f);
			horizontalScrollbarVisibility = (ScrollbarVisibility)(int)Num("horizontal_visibility", 0);
			verticalScrollbarVisibility = (ScrollbarVisibility)(int)Num("vertical_visibility", 0);
			calls = i.ContainsKey("calls") ? i["calls"].AsGodotArray() : new Godot.Collections.Array();
		}

		bool Flag(string k, bool def) => info.ContainsKey(k) ? System.Convert.ToBoolean(info[k].Obj) : def;
		float Num(string k, float def) => info.ContainsKey(k) ? System.Convert.ToSingle(info[k].Obj) : def;

		// Content, viewport and scrollbars are looked up once the whole imported tree is in place.
		void Resolve()
		{
			if (resolved || info == null || Node == null) return;
			contentC = contentC ?? UnityScroll.Find(Node, info, "content");
			if (contentC == null) return;
			resolved = true;
			viewportC = viewportC ?? UnityScroll.Find(Node, info, "viewport") ?? contentC.GetParent() as Godot.Control ?? Node;
			hBarC = hBarC ?? UnityScroll.Find(Node, info, "horizontal_scrollbar");
			vBarC = vBarC ?? UnityScroll.Find(Node, info, "vertical_scrollbar");
			hBar = hBar ?? UnityScroll.Component<Scrollbar>(hBarC);
			vBar = vBar ?? UnityScroll.Component<Scrollbar>(vBarC);
			Hook(hBar, 0);
			Hook(vBar, 1);
		}

		readonly HashSet<Scrollbar> hooked = new HashSet<Scrollbar>();
		void Hook(Scrollbar bar, int axis)
		{
			if (bar == null || !hooked.Add(bar)) return;
			// A ScrollRect sets its scrollbars' directions (left to right, bottom to top).
			bar.direction = axis == 0 ? Scrollbar.Direction.LeftToRight : Scrollbar.Direction.BottomToTop;
			bar.onValueChanged.AddListener(v => { if (!syncing) SetNormalized(axis, v); });
		}

		static float RubberDelta(float over, float viewSize) => (1f - 1f / (Mathf.Abs(over) * 0.55f / viewSize + 1f)) * viewSize * Mathf.Sign(over);

		float Offset(int axis, float pos)
		{
			Limits(axis, out var lo, out var hi);
			return pos > hi ? hi - pos : pos < lo ? lo - pos : 0f;
		}

		internal bool DragPending => pressed && (dragging || (UnityRuntime.Tree.Root.GetMousePosition() - pressMouse).Length() > 5f);

		bool OverBar(Godot.Vector2 mouse) => UnityScroll.Inside(hBarC, mouse) || UnityScroll.Inside(vBarC, mouse);

		internal void Tick(float dt)
		{
			Resolve();
			if (!resolved || !enabled || !gameObject.activeInHierarchy || !Node.IsInsideTree() || dt <= 0f) return;
			var mouse = UnityRuntime.Tree.Root.GetMousePosition();
			bool down = Godot.Input.IsMouseButtonPressed(Godot.MouseButton.Left);
			bool inside = UnityScroll.Inside(Node, mouse);
			float scale = UnityScroll.CanvasScale(Node);
			var before = new Godot.Vector2(Pos(0), Pos(1));
			if (down && !wasDown && inside && !OverBar(mouse)) { pressed = true; dragging = false; pressMouse = mouse; }
			if (!down) { pressed = false; dragging = false; }
			if (pressed && down && !dragging && (mouse - pressMouse).Length() > 5f)
			{
				dragging = true;
				vx = vy = 0;
				pressMouse = mouse;
				startPos = before;
			}
			var pos = before;
			if (dragging)
			{
				var total = (mouse - pressMouse) / scale;
				for (int axis = 0; axis < 2; axis++)
				{
					if (axis == 0 ? !horizontal : !vertical) continue;
					float target = (axis == 0 ? startPos.X + total.X : startPos.Y + total.Y);
					if (movementType != MovementType.Unrestricted)
					{
						float offset = Offset(axis, target);
						target += offset;
						if (movementType == MovementType.Elastic && offset != 0f) target -= RubberDelta(offset, ViewSize(axis));
					}
					if (axis == 0) pos.X = target; else pos.Y = target;
				}
				float nvx = (pos.X - before.X) / dt, nvy = (pos.Y - before.Y) / dt;
				vx = Mathf.Lerp(vx, nvx, Mathf.Min(1f, dt * 10f));
				vy = Mathf.Lerp(vy, nvy, Mathf.Min(1f, dt * 10f));
			}
			else
			{
				if (inside && UnityScroll.wheel != 0f && (horizontal || vertical))
				{
					float d = UnityScroll.wheel * scrollSensitivity;
					if (vertical) pos.Y += d; else pos.X += d;
				}
				for (int axis = 0; axis < 2; axis++)
				{
					if (axis == 0 ? !horizontal : !vertical) continue;
					float p = axis == 0 ? pos.X : pos.Y;
					float v = axis == 0 ? vx : vy;
					float offset = movementType != MovementType.Unrestricted ? Offset(axis, p) : 0f;
					if (offset != 0f || v != 0f)
					{
						if (movementType == MovementType.Elastic && offset != 0f)
						{
							p = Mathf.SmoothDamp(p, p + offset, ref v, elasticity, Mathf.Infinity, dt);
							if (Mathf.Abs(v) < 1f) v = 0f;
						}
						else if (inertia)
						{
							v *= Mathf.Pow(decelerationRate, dt);
							if (Mathf.Abs(v) < 1f) v = 0f;
							p += v * dt;
						}
						else v = 0f;
					}
					if (movementType == MovementType.Clamped)
					{
						float o = Offset(axis, p);
						if (o != 0f) { p += o; v = 0f; }
					}
					if (axis == 0) { pos.X = p; vx = v; } else { pos.Y = p; vy = v; }
				}
			}
			if (!Mathf.Approximately(pos.X, before.X) || !Mathf.Approximately(pos.Y, before.Y)) contentC.Position = pos;
			Report();
		}

		// Scrollbars follow the content; the event fires when the normalized position changes.
		internal void Report()
		{
			if (!resolved) return;
			float hs = ViewSize(0), vs = ViewSize(1), cw = ContentSize(0), ch = ContentSize(1);
			syncing = true;
			try
			{
				if (hBar != null) hBar.Follow(Norm(0), cw > hs ? Mathf.Clamp01(hs / cw) : 1f, cw > hs + 0.01f || horizontalScrollbarVisibility == ScrollbarVisibility.Permanent);
				if (vBar != null) vBar.Follow(Norm(1), ch > vs ? Mathf.Clamp01(vs / ch) : 1f, ch > vs + 0.01f || verticalScrollbarVisibility == ScrollbarVisibility.Permanent);
			}
			finally { syncing = false; }
			var n = new Godot.Vector2(Norm(0), Norm(1));
			if (n.DistanceTo(lastNormalized) > 0.0001f)
			{
				lastNormalized = n;
				var v = new Vector2(n.X, n.Y);
				onValueChanged.Invoke(v);
				if (calls != null && calls.Count > 0) UnityUI.Invoke(calls, Node, v);
			}
		}
	}

	public class Scrollbar : Selectable
	{
		public enum Direction { LeftToRight, RightToLeft, BottomToTop, TopToBottom }
		public class ScrollEvent : UnityEvent<float> { }

		public ScrollEvent onValueChanged { get; } = new ScrollEvent();
		public Direction direction { get => dir; set { dir = value; UpdateHandle(); } }
		public int numberOfSteps { get; set; }

		Direction dir;
		float val, barSize = 0.2f;
		Godot.Control handleC;
		Godot.Collections.Array calls = new Godot.Collections.Array();
		bool grabbing;
		float grabOffset;
		Godot.Control Node => gameObject.node as Godot.Control;

		public float value
		{
			get => val;
			set { Set(value, true); }
		}

		public float size
		{
			get => barSize;
			set { barSize = Mathf.Clamp01(value); UpdateHandle(); }
		}

		public RectTransform handleRect => HandleControl() == null ? null : GameObject.FromNode(handleC)?.transform as RectTransform;
		public void SetValueWithoutNotify(float v) { Set(v, false); }

		internal void Setup(Godot.Collections.Dictionary info)
		{
			dir = (Direction)(info.ContainsKey("direction") ? System.Convert.ToInt32(info["direction"].Obj) : 0);
			val = info.ContainsKey("value") ? System.Convert.ToSingle(info["value"].Obj) : 0f;
			barSize = info.ContainsKey("size") ? System.Convert.ToSingle(info["size"].Obj) : 0.2f;
			numberOfSteps = info.ContainsKey("steps") ? System.Convert.ToInt32(info["steps"].Obj) : 0;
			calls = info.ContainsKey("calls") ? info["calls"].AsGodotArray() : calls;
			handleC = UnityScroll.Find(Node, info, "handle");
			UpdateHandle();
		}

		Godot.Control HandleControl()
		{
			if (handleC == null && Node != null && UnityScroll.Has(Node, "Scrollbar")) handleC = UnityScroll.Find(Node, UnityScroll.Part(Node, "Scrollbar"), "handle");
			return handleC;
		}

		bool Vertical => dir == Direction.BottomToTop || dir == Direction.TopToBottom;
		bool Reverse => dir == Direction.RightToLeft || dir == Direction.TopToBottom;

		void Set(float v, bool notify)
		{
			v = Mathf.Clamp01(v);
			if (numberOfSteps > 1) v = Mathf.Round(v * (numberOfSteps - 1)) / (numberOfSteps - 1);
			if (Mathf.Approximately(v, val)) return;
			val = v;
			UpdateHandle();
			if (!notify) return;
			onValueChanged.Invoke(val);
			if (calls.Count > 0) UnityUI.Invoke(calls, Node, val);
		}

		// Used by the ScrollRect: no events, optional hiding when the content fits.
		internal void Follow(float v, float s, bool visible)
		{
			val = Mathf.Clamp01(v);
			barSize = Mathf.Clamp01(s);
			if (Node != null) Node.Visible = visible;
			UpdateHandle();
		}

		// Unity moves the handle's anchors: the offsets stay as authored.
		void UpdateHandle()
		{
			var h = HandleControl();
			if (h == null) return;
			float movement = Mathf.Clamp01(val) * (1f - barSize);
			float lo = Reverse ? 1f - movement - barSize : movement;
			float hi = Reverse ? 1f - movement : movement + barSize;
			if (Vertical)
			{
				h.AnchorBottom = 1f - lo; h.AnchorTop = 1f - hi;
				h.AnchorBottom = 1f - lo; h.AnchorTop = 1f - hi;
			}
			else
			{
				h.AnchorRight = hi; h.AnchorLeft = lo;
				h.AnchorRight = hi; h.AnchorLeft = lo;
			}
		}

		// Dragging the handle or clicking the track.
		internal void Tick()
		{
			var node = Node;
			var h = HandleControl();
			if (node == null || h == null || !node.IsInsideTree() || !interactable) return;
			var area = h.GetParent() as Godot.Control ?? node;
			var mouse = UnityRuntime.Tree.Root.GetMousePosition();
			bool down = Godot.Input.IsMouseButtonPressed(Godot.MouseButton.Left);
			if (down && !ScrollRect.wasDown && UnityScroll.Inside(node, mouse))
			{
				grabbing = true;
				var local = area.GetGlobalTransformWithCanvas().AffineInverse() * mouse;
				float cur = Vertical ? local.Y : local.X;
				float start = Vertical ? h.Position.Y : h.Position.X;
				float len = Vertical ? h.Size.Y : h.Size.X;
				grabOffset = cur >= start && cur <= start + len ? cur - start : len * 0.5f;
			}
			if (!down) grabbing = false;
			if (!grabbing) return;
			var l = area.GetGlobalTransformWithCanvas().AffineInverse() * mouse;
			float handleLen = Vertical ? h.Size.Y : h.Size.X;
			float span = (Vertical ? area.Size.Y : area.Size.X) - handleLen;
			float t = span > 0.001f ? Mathf.Clamp01(((Vertical ? l.Y : l.X) - grabOffset) / span) : 0f;
			switch (dir)
			{
				case Direction.LeftToRight: Set(t, true); break;
				case Direction.RightToLeft: Set(1f - t, true); break;
				case Direction.BottomToTop: Set(1f - t, true); break;
				default: Set(t, true); break;
			}
		}
	}

	// Shared by Dropdown and TMP_Dropdown: the Godot OptionButton shows the choices, Unity's children draw the closed state.
	public abstract class DropdownBase : Selectable
	{
		protected Godot.OptionButton O => (Godot.OptionButton)C;
		Godot.Collections.Dictionary info;
		protected abstract string[] OptionTexts();
		protected abstract void SetCaption(Godot.Control caption, string text);
		protected abstract void Notify(int v);

		internal void Setup(Godot.Collections.Dictionary i) { info = i; RefreshShownValue(); }
		internal void Selected(int v) { RefreshShownValue(); Fire(v); }

		// The C# event and the calls set in the Inspector both fire (once, from the component that is asked for first).
		void Fire(int v)
		{
			Notify(v);
			// Dropdown and TMP_Dropdown share the node: the Inspector's calls run once per change.
			long marker = (long)Time.frameCount * 1000 + v;
			if (C.HasMeta("_dd_fired") && (long)C.GetMeta("_dd_fired") == marker) return;
			C.SetMeta("_dd_fired", marker);
			if (info != null && info.ContainsKey("calls") && info["calls"].AsGodotArray().Count > 0) UnityUI.Invoke(info["calls"].AsGodotArray(), C, v);
		}

		public int value
		{
			get => O.Selected;
			set { if (value == O.Selected) return; Sync(); if (value >= 0 && value < O.ItemCount) O.Select(value); RefreshShownValue(); Fire(value); }
		}

		public void SetValueWithoutNotify(int v) { Sync(); if (v >= 0 && v < O.ItemCount) O.Select(v); RefreshShownValue(); }

		protected void Sync()
		{
			var texts = OptionTexts();
			int keep = O.Selected;
			O.Clear();
			foreach (var t in texts) O.AddItem(t);
			if (keep >= 0 && keep < texts.Length) O.Select(keep);
		}

		public void RefreshShownValue()
		{
			Sync();
			if (info == null) return;
			var caption = UnityScroll.Find(C, info, "caption_text");
			var texts = OptionTexts();
			if (caption != null) SetCaption(caption, O.Selected >= 0 && O.Selected < texts.Length ? texts[O.Selected] : "");
		}

		public void Show() { O.ShowPopup(); }
		public void Hide() { O.GetPopup().Hide(); }
	}

	public class Dropdown : DropdownBase
	{
		[Serializable]
		public class OptionData
		{
			public string text;
			public Sprite image;
			public OptionData() { }
			public OptionData(string text) { this.text = text; }
			public OptionData(string text, Sprite image) { this.text = text; this.image = image; }
		}
		public class DropdownEvent : UnityEvent<int> { }

		public DropdownEvent onValueChanged { get; } = new DropdownEvent();
		public List<OptionData> options { get; set; } = new List<OptionData>();
		bool loaded;

		public Text captionText => caption<Text>();
		T caption<T>() where T : class => UnityScroll.Component<T>(UnityScroll.Find(C, UnityScroll.Part(C, "Dropdown"), "caption_text"));

		void Load()
		{
			if (loaded) return;
			loaded = true;
			if (options.Count == 0)
				for (int i = 0; i < O.ItemCount; i++) options.Add(new OptionData(O.GetItemText(i)));
		}

		protected override string[] OptionTexts() { Load(); var r = new string[options.Count]; for (int i = 0; i < r.Length; i++) r[i] = options[i].text ?? ""; return r; }
		protected override void SetCaption(Godot.Control c, string t) { var tc = UnityScroll.Component<Text>(c); if (tc != null) tc.text = t; }
		protected override void Notify(int v) => onValueChanged.Invoke(v);

		public void AddOptions(List<string> list) { Load(); foreach (var s in list) options.Add(new OptionData(s)); RefreshShownValue(); }
		public void AddOptions(List<OptionData> list) { Load(); options.AddRange(list); RefreshShownValue(); }
		public void ClearOptions() { Load(); options.Clear(); O.Clear(); RefreshShownValue(); }
	}
}

namespace TMPro
{
	using UnityEngine;
	using UnityEngine.Events;
	using UnityEngine.UI;

	public class TMP_Dropdown : DropdownBase
	{
		[Serializable]
		public class OptionData
		{
			public string text;
			public Sprite image;
			public OptionData() { }
			public OptionData(string text) { this.text = text; }
			public OptionData(string text, Sprite image) { this.text = text; this.image = image; }
		}
		public class DropdownEvent : UnityEvent<int> { }

		public DropdownEvent onValueChanged { get; } = new DropdownEvent();
		public List<OptionData> options { get; set; } = new List<OptionData>();
		bool loaded;

		public TMP_Text captionText => UnityScroll.Component<TMP_Text>(UnityScroll.Find(C, UnityScroll.Part(C, "Dropdown"), "caption_text"));

		void Load()
		{
			if (loaded) return;
			loaded = true;
			if (options.Count == 0)
				for (int i = 0; i < O.ItemCount; i++) options.Add(new OptionData(O.GetItemText(i)));
		}

		protected override string[] OptionTexts() { Load(); var r = new string[options.Count]; for (int i = 0; i < r.Length; i++) r[i] = options[i].text ?? ""; return r; }
		protected override void SetCaption(Godot.Control c, string t) { var tc = UnityScroll.Component<TMP_Text>(c); if (tc != null) tc.text = t; }
		protected override void Notify(int v) => onValueChanged.Invoke(v);

		public void AddOptions(List<string> list) { Load(); foreach (var s in list) options.Add(new OptionData(s)); RefreshShownValue(); }
		public void AddOptions(List<OptionData> list) { Load(); options.AddRange(list); RefreshShownValue(); }
		public void ClearOptions() { Load(); options.Clear(); O.Clear(); RefreshShownValue(); }
	}
}
