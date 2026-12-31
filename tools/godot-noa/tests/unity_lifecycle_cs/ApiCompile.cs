using UnityEngine.InputSystem;
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.UI;
using UnityEngine.Video;

// Compile-only: Unity code shapes that the compat layer must accept. Never run.
public class ApiCompile : MonoBehaviour
{
    SkinnedMeshRenderer skinned; Material material; Collider2D col2d; BoxCollider2D box; CircleCollider2D circle; Canvas canvas;
    Animator animator; AudioSource audio; Rigidbody2D rb2d; LineRenderer line; RectTransform rect; ParticleSystem particles;
    Renderer rend; GameObject other; Transform tr; VideoPlayer video;

    void Never()
    {
        BroadcastMessage("A"); BroadcastMessage("A", 1); BroadcastMessage("A", 1, SendMessageOptions.DontRequireReceiver); BroadcastMessage("A", SendMessageOptions.DontRequireReceiver);
        other.BroadcastMessage("A", SendMessageOptions.DontRequireReceiver);
        var a = FindObjectsByType<Rigidbody2D>(FindObjectsSortMode.None);
        var b = FindObjectsByType<Rigidbody2D>(FindObjectsInactive.Include, FindObjectsSortMode.InstanceID);
        var b2 = Object.FindObjectsByType<Collider2D>(FindObjectsInactive.Exclude, FindObjectsSortMode.None);
        var f = FindFirstObjectByType<Rigidbody2D>(); var f2 = FindAnyObjectByType<Rigidbody2D>(FindObjectsInactive.Include); var f3 = FindFirstObjectByType<Rigidbody2D>(FindObjectsInactive.Include);
        audio.Play(); audio.Play(0UL); audio.PlayDelayed(0.1f); audio.PlayScheduled(1.0); particles.Play(); particles.Play(true); video.Play();
        var block = new MaterialPropertyBlock(); rend.GetPropertyBlock(block); rend.SetPropertyBlock(block); rend.GetPropertyBlock(block, 0); rend.SetPropertyBlock(block, 0);
        CancelInvoke(); CancelInvoke("A"); CancelInvoke(nameof(Never)); other.GetComponent<MonoBehaviour>().CancelInvoke();
        var list = new List<Rigidbody2D>(); GetComponents(list); GetComponents<Rigidbody2D>(list); GetComponentsInChildren(list); GetComponentsInChildren<Rigidbody2D>(true, list); GetComponentsInParent<Rigidbody2D>(true, list);
        var arr = GetComponents(typeof(Rigidbody2D)); var arr2 = other.GetComponents(typeof(Rigidbody2D)); var arr3 = other.GetComponents<Rigidbody2D>();
        var c1 = other.AddComponent(typeof(Rigidbody2D)); var c2 = gameObject.AddComponent(typeof(Rigidbody2D)) as Rigidbody2D;
        var m = new Material(Shader.Find("Unlit/Color")); var m2 = new Material(material); var m3 = new Material("shader"); var m4 = new Material(Shader.Find("Sprites/Default")) { color = Color.red };
        var g1 = new GameObject(); var g2 = new GameObject("x"); var g3 = new GameObject("x", typeof(Rigidbody2D), typeof(BoxCollider2D)); var g4 = new GameObject("x", new System.Type[] { typeof(Rigidbody2D) });
        var other2 = other.gameObject; var vec = material.GetVector("_V"); var mesh = skinned.sharedMesh; skinned.sharedMesh = mesh;
        var bounds = col2d.bounds; var bb = box.bounds; var cb = circle.bounds; var off = box.offset; box.offset = Vector2.zero; circle.offset = Vector2.zero;
        var cam = canvas.worldCamera; canvas.worldCamera = Camera.main;
        var bone = animator.GetBoneTransform(HumanBodyBones.Head); animator.updateMode = AnimatorUpdateMode.UnscaledTime; var um = animator.updateMode;
        animator.CrossFade("s", 0.1f); animator.CrossFade("s", 0.1f, 0); animator.CrossFade("s", 0.1f, 0, 0f); animator.CrossFade(Animator.StringToHash("s"), 0.1f);
        animator.CrossFadeInFixedTime("s", 0.1f); animator.CrossFadeInFixedTime("s", 0.1f, 0, 0f); animator.CrossFadeInFixedTime(1, 0.1f);
        animator.SetFloat("s", 1f, 0.1f, 0.016f); animator.SetFloat(Animator.StringToHash("s"), 1f, 0.1f, 0.016f); animator.applyRootMotion = false; animator.Rebind(); animator.Update(0.1f); var hs = animator.HasState(0, Animator.StringToHash("s")); animator.Play(Animator.StringToHash("s"), 1, 0f); animator.PlayInFixedTime("s", 0, 0f); animator.cullingMode = AnimatorCullingMode.AlwaysAnimate; var gp = animator.GetParameter(0); var ci = animator.GetCurrentAnimatorClipInfo(0); var cl = ci.Length > 0 ? ci[0].clip : null; animator.CrossFadeInFixedTime("s", 0.1f, 0, 0f, 0f); var ii = animator.isInitialized;
        var act = isActiveAndEnabled; var act2 = animator.isActiveAndEnabled; var act3 = audio.isActiveAndEnabled;
        audio.SetCustomCurve(AudioSourceCurveType.CustomRolloff, AnimationCurve.Linear(0, 1, 1, 0)); audio.panStereo = 0.5f; var p = audio.panStereo; audio.enabled = false; var en = audio.enabled;
        audio.timeSamples = 5; var ts = audio.timeSamples; var spec = new float[64]; audio.GetSpectrumData(spec, 0, FFTWindow.Rectangular); var spec2 = audio.GetSpectrumData(64, 0, FFTWindow.Hamming); audio.bypassReverbZones = true;
        rb2d.linearVelocity = Vector2.one; var lv = rb2d.linearVelocity; rb2d.linearDamping = 1f; var ld = rb2d.linearDamping; rb2d.angularDamping = 1f; var ad = rb2d.angularDamping;
        line.colorGradient = new Gradient(); var cg = line.colorGradient; line.widthCurve = AnimationCurve.Linear(0, 1, 1, 1); var wc = line.widthCurve; line.widthMultiplier = 2f;
        rect.anchoredPosition3D = Vector3.zero; var ap = rect.anchoredPosition3D;
        var l2w = transform.localToWorldMatrix; var w2l = transform.worldToLocalMatrix; var l2w2 = tr.localToWorldMatrix; var rl = rect.localToWorldMatrix;
        var v = Vector2.zero; v.Set(1f, 2f); var v3 = Vector3.zero; v3.Set(1, 2, 3);
        particles.Simulate(1f); particles.Simulate(1f, true); particles.Simulate(1f, true, true); particles.Simulate(1f, true, true, true);
    }
}

// Input System shapes: a generated action class (wraps an asset read from JSON), PlayerInput messages, rebinding, users.
public class ApiCompileInput : MonoBehaviour, UnityEngine.InputSystem.IInputActionCollection2, System.IDisposable
{
    public UnityEngine.InputSystem.InputActionAsset asset { get; }
    readonly UnityEngine.InputSystem.InputActionMap m_Player;
    readonly UnityEngine.InputSystem.InputAction m_Move;
    int m_SchemeIndex = -1;
    public ApiCompileInput()
    {
        asset = UnityEngine.InputSystem.InputActionAsset.FromJson("{}");
        m_Player = asset.FindActionMap("Player", throwIfNotFound: true);
        m_Move = m_Player.FindAction("Move", throwIfNotFound: true);
        m_Move.performed += ctx => { var v = ctx.ReadValue<Vector2>(); };
        m_Move.canceled += ctx => { var b = ctx.ReadValueAsButton(); var ph = ctx.phase; };
    }
    public UnityEngine.InputSystem.InputBinding? bindingMask { get => asset.bindingMask; set => asset.bindingMask = value; }
    public UnityEngine.InputSystem.Utilities.ReadOnlyArray<UnityEngine.InputSystem.InputDevice>? devices { get => asset.devices; set => asset.devices = value; }
    public UnityEngine.InputSystem.Utilities.ReadOnlyArray<UnityEngine.InputSystem.InputControlScheme> controlSchemes => asset.controlSchemes;
    public bool Contains(UnityEngine.InputSystem.InputAction action) => asset.Contains(action);
    public System.Collections.Generic.IEnumerator<UnityEngine.InputSystem.InputAction> GetEnumerator() => asset.GetEnumerator();
    System.Collections.IEnumerator System.Collections.IEnumerable.GetEnumerator() => GetEnumerator();
    public void Enable() => asset.Enable();
    public void Disable() => asset.Disable();
    public System.Collections.Generic.IEnumerable<UnityEngine.InputSystem.InputBinding> bindings => asset.bindings;
    public UnityEngine.InputSystem.InputAction FindAction(string actionNameOrId, bool throwIfNotFound = false) => asset.FindAction(actionNameOrId, throwIfNotFound);
    public int FindBinding(UnityEngine.InputSystem.InputBinding bindingMask, out UnityEngine.InputSystem.InputAction action) => asset.FindBinding(bindingMask, out action);
    public void Dispose() => UnityEngine.Object.Destroy(asset);
    public UnityEngine.InputSystem.InputControlScheme KeyboardScheme { get { if (m_SchemeIndex == -1) m_SchemeIndex = asset.FindControlSchemeIndex("Keyboard&Mouse"); return asset.controlSchemes[m_SchemeIndex]; } }

    void OnMove(UnityEngine.InputSystem.InputValue value) { var v = value.Get<Vector2>(); var pressed = value.isPressed; }
    void Rebind(UnityEngine.InputSystem.InputAction action)
    {
        var op = action.PerformInteractiveRebinding().WithControlsExcluding("<Mouse>/position").WithCancelingThrough("<Keyboard>/escape")
            .OnComplete(o => { o.Dispose(); }).OnCancel(o => o.Dispose()).Start();
        action.ApplyBindingOverride(0, "<Keyboard>/k"); action.RemoveAllBindingOverrides();
        var name = action.GetBindingDisplayString(0); var nm2 = action.GetBindingDisplayString(UnityEngine.InputSystem.InputBinding.DisplayStringOptions.DontIncludeInteractions);
        action.AddCompositeBinding("2DVector").With("Up", "<Keyboard>/w").With("Down", "<Keyboard>/s");
        action.AddBinding("<Gamepad>/leftStick").WithGroup("Gamepad");
        var json = asset.SaveBindingOverridesAsJson(); asset.LoadBindingOverridesFromJson(json);
        var user = UnityEngine.InputSystem.Users.InputUser.PerformPairingWithDevice(UnityEngine.InputSystem.Keyboard.current);
        user.AssociateActionsWithUser(this); user.ActivateControlScheme("Keyboard&Mouse");
        UnityEngine.InputSystem.Users.InputUser.onChange += (u, change, device) => { };
        var pi = GetComponent<UnityEngine.InputSystem.PlayerInput>();
        pi.onActionTriggered += c => { }; pi.SwitchCurrentActionMap("UI"); var scheme = pi.currentControlScheme; var map = pi.currentActionMap; var acts = pi.actions;
        pi.onControlsChanged += p => { }; pi.DeactivateInput(); pi.ActivateInput(); var idx = pi.playerIndex;
        var touch = UnityEngine.InputSystem.Touchscreen.current; if (touch != null) { var pos = touch.primaryTouch.position.ReadValue(); var pressed = touch.primaryTouch.press.isPressed; }
        UnityEngine.InputSystem.InputSystem.onActionChange += (obj, ch) => { if (ch == UnityEngine.InputSystem.InputActionChange.ActionPerformed) { var a = (UnityEngine.InputSystem.InputAction)obj; } };
        UnityEngine.Application.focusChanged += focus => { };
        var stick = GetComponent<UnityEngine.InputSystem.OnScreen.OnScreenStick>(); stick.movementRange = 10f; var cp = stick.controlPath;
    }
}
