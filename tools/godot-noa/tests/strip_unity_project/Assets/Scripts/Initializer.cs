using UnityEngine;

public static class Initializer
{
	[RuntimeInitializeOnLoadMethod]
	static void Init()
	{
		var path = "res://Assets/Data/from_initializer.json";
	}
}
