using Godot;
using System;

// Plays the imported 3D arena by script: jumps, then rolls the ball to the right through three pickups into a hazard.
public partial class Playthrough3D : Node
{
    int frame;
    int failures;
    bool finished;
    float maxY;
    float yawOfPickup;
    bool jumped;
    bool pressedRight;

    void Check(bool ok, string what) { GD.Print(ok ? "ok   " : "FAIL ", what); if (!ok) failures++; }
    static void Key(Key k, bool pressed) => Input.ParseInputEvent(new InputEventKey { Keycode = k, PhysicalKeycode = k, Pressed = pressed });

    public override void _PhysicsProcess(double delta)
    {
        if (finished) return;
        frame++;
        var gm = GameManager3D.Instance;
        var ballGo = UnityEngine.GameObject.Find("Ball");
        if (gm == null || ballGo == null) { if (frame > 300) Finish("scene never started"); return; }
        var ball = ballGo.GetComponent<Ball>();
        float y = ballGo.transform.position.y;
        if (frame == 30)
        {
            Check(ball != null && ball.grounded, $"the ball rests on the ground and the downward raycast hits it (y {y:0.00})");
            Check(Mathf.Abs(y - 0.5f) < 0.1f, $"the ball sits on top of the ground, radius 0.5 (y {y:0.00})");
            var p = UnityEngine.GameObject.Find("Pickup2");
            yawOfPickup = p != null ? p.transform.eulerAngles.y : -1f;
            Check(yawOfPickup > 1f && yawOfPickup < 359f, $"Pickup.Update rotated the pickup with Rotate (yaw {yawOfPickup:0.0})");
            Key(Godot.Key.Space, true);
        }
        if (frame == 32) Key(Godot.Key.Space, false);
        if (frame == 45) CheckAnimator(true);
        if (frame == 55) CheckAnimator(false);
        if (frame > 32 && frame < 60) maxY = Mathf.Max(maxY, y);
        if (frame == 60)
        {
            jumped = maxY > 0.9f;
            Check(jumped, $"Space jumped: the impulse lifted the ball (max y {maxY:0.00})");
            Key(Godot.Key.D, true);
            pressedRight = true;
        }
        if (frame > 60 && (gm.hits >= 1 && gm.score == 6 || frame > 900)) Finish(gm.hits >= 1 ? "hit the hazard" : "timeout");
    }

    float firstYaw;
    void CheckAnimator(bool first)
    {
        var beacon = UnityEngine.GameObject.Find("Beacon");
        var animator = beacon?.GetComponent<UnityEngine.Animator>();
        if (beacon == null || animator == null) { Check(false, "the Beacon has an Animator component"); return; }
        if (first)
        {
            firstYaw = beacon.transform.eulerAngles.y;
            Check(animator.layerCount == 2 && animator.GetLayerIndex("Lift") == 1, $"the controller has two layers (count {animator.layerCount}, 'Lift' is {animator.GetLayerIndex("Lift")})");
            Check(Mathf.Abs(animator.GetLayerWeight(1) - 0.75f) < 0.001f, $"layer weight comes from the controller (got {animator.GetLayerWeight(1)})");
            Check(beacon.transform.position.y > 1.4f, $"the override layer moved the beacon up (y {beacon.transform.position.y:0.00})");
            Check(animator.IsInState("Spinning"), "the base layer state machine is in its default state");
            animator.SetLayerWeight(1, 0.25f);
            Check(Mathf.Abs(animator.GetLayerWeight(1) - 0.25f) < 0.001f, "SetLayerWeight changes the weight");
        }
        else
        {
            float yaw = beacon.transform.eulerAngles.y;
            Check(Mathf.Abs(UnityEngine.Mathf.DeltaAngle(yaw, firstYaw)) > 5f, $"the base layer keeps spinning the beacon (yaw {firstYaw:0} -> {yaw:0})");
        }
    }

    void Finish(string why)
    {
        finished = true;
        Key(Godot.Key.D, false);
        var gm = GameManager3D.Instance;
        var ballGo = UnityEngine.GameObject.Find("Ball");
        GD.Print($"playthrough ended after {frame} physics frames: {why}");
        Check(gm != null && gm.score == 1 + 2 + 3, $"three pickups collected through OnTriggerEnter, score 6 (got {gm?.score})");
        Check(UnityEngine.GameObject.Find("Pickup0") == null && UnityEngine.GameObject.Find("Pickup2") == null, "collected pickups were destroyed");
        Check(gm != null && gm.hits >= 1, $"OnCollisionEnter reported the hazard (hits {gm?.hits})");
        Check(gm != null && gm.bonusReady, "the coroutine with WaitForSeconds(0.5) finished");
        Check(ballGo != null && ballGo.transform.position.x > 10f && Mathf.Abs(ballGo.transform.position.z) < 2f, $"the ball rolled right along +X (pos {ballGo?.transform.position})");
        var lift = UnityEngine.GameObject.Find("Lift")?.GetComponent<Lift>();
        Check(lift != null && lift.highest > 2.9f && UnityEngine.GameObject.Find("Lift").transform.position.y < 3.2f, $"Translate in world space moved the lift up to {lift?.highest:0.00} and back");
        var cam = UnityEngine.Camera.main;
        var camGo = UnityEngine.GameObject.Find("Main Camera");
        Check(cam != null && camGo != null, "Camera.main finds the camera");
        if (cam != null && ballGo != null)
        {
            var expected = ballGo.transform.position + new UnityEngine.Vector3(0, 6, -8);
            Check(UnityEngine.Vector3.Distance(camGo.transform.position, expected) < 0.2f, $"FollowCamera keeps its offset behind the ball (Unity z mirrored): {camGo.transform.position} vs {expected}");
            var toBall = (ballGo.transform.position - camGo.transform.position).normalized;
            Check(UnityEngine.Vector3.Dot(camGo.transform.forward, toBall) > 0.99f, "LookAt points the camera at the ball");
        }
        // LineRenderer made at run time draws a camera-facing ribbon: 2 segments of 2 triangles = 12 vertices.
        var lineGo = new UnityEngine.GameObject("Rope");
        var lr = lineGo.AddComponent<UnityEngine.LineRenderer>();
        lr.positionCount = 3;
        lr.SetPosition(0, new UnityEngine.Vector3(0, 1, 0)); lr.SetPosition(1, new UnityEngine.Vector3(2, 1, 0)); lr.SetPosition(2, new UnityEngine.Vector3(2, 3, 0));
        lr.startWidth = 0.2f; lr.endWidth = 0.1f;
        var drawn = lineGo.node.GetNodeOrNull<Godot.MeshInstance3D>("LineRendererMesh");
        var im = drawn?.Mesh as Godot.ImmediateMesh;
        Check(im != null && im.GetSurfaceCount() == 1 && im.GetAabb().Size.Y > 1.5f, $"LineRenderer drew its ribbon (surfaces {im?.GetSurfaceCount()}, height {im?.GetAabb().Size.Y:0.0})");
        Check(lr.positionCount == 3 && lr.GetPosition(1).x == 2f, "LineRenderer keeps its positions");
        GD.Print(failures == 0 ? "ALL OK" : "FAILURES: " + failures);
        GetTree().Quit(failures == 0 ? 0 : 1);
    }
}
