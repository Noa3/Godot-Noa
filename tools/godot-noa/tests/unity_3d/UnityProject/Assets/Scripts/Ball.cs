using UnityEngine;

public class Ball : MonoBehaviour
{
    public float force = 20f;
    public float jumpImpulse = 5f;
    public LayerMask groundMask = ~0;
    public GameManager3D manager;
    public bool grounded;
    Rigidbody rb;
    bool jumpRequested;

    void Awake() { rb = GetComponent<Rigidbody>(); }

    void Update()
    {
        if (Input.GetKeyDown(KeyCode.Space)) jumpRequested = true;
    }

    void FixedUpdate()
    {
        float h = Input.GetAxisRaw("Horizontal"), v = Input.GetAxisRaw("Vertical");
        rb.AddForce(new Vector3(h, 0f, v) * force);
        grounded = Physics.Raycast(transform.position, Vector3.down, 0.6f, groundMask);
        if (jumpRequested && grounded) rb.AddForce(Vector3.up * jumpImpulse, ForceMode.Impulse);
        jumpRequested = false;
    }

    void OnTriggerEnter(Collider other)
    {
        if (!other.CompareTag("Pickup")) return;
        manager.AddScore(other.GetComponent<Pickup>().value);
        Destroy(other.gameObject);
    }

    void OnCollisionEnter(Collision c)
    {
        if (c.gameObject.CompareTag("Hazard")) manager.Hit();
    }
}
