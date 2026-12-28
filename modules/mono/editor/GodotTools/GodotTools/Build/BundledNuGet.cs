using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Security.Cryptography;
using System.Text.RegularExpressions;
using Godot;
using GodotTools.Internals;
using Directory = System.IO.Directory;
using File = System.IO.File;
using Path = System.IO.Path;

namespace GodotTools.Build
{
    /// <summary>
    /// Makes the packages that ship with the editor (<c>GodotSharp/Tools/nupkgs</c>) usable by the build, without
    /// touching the user's own NuGet configuration. A version that is not on nuget.org (every development build,
    /// for example <c>4.9.0-dev</c>) would otherwise fail with "The SDK 'Godot.NET.Sdk/4.9.0-dev' specified could
    /// not be found", because the SDK is resolved before any project property is read.
    /// <list type="bullet">
    /// <item>The SDK resolver finds packages in a NuGet fallback folder (<c>NUGET_FALLBACK_PACKAGES</c>). The
    /// bundled packages are unpacked into one in the editor's user data folder, in the layout NuGet expects.</item>
    /// <item>Restoring GodotSharp and the source generators uses the bundled folder as an extra package source
    /// (<c>RestoreAdditionalProjectSources</c>).</item>
    /// </list>
    /// Nothing happens when the editor has no bundled packages.
    /// </summary>
    public static class BundledNuGet
    {
        public const string FallbackVariable = "NUGET_FALLBACK_PACKAGES";
        private const string SourceProperty = "RestoreAdditionalProjectSources";

        public static string NupkgsDir => Path.Combine(GodotSharpDirs.DataEditorToolsDir, "nupkgs");

        private static string FallbackDir => Path.Combine(GodotSharpDirs.MonoUserDir, "nuget_fallback");

        public static void Apply(ProcessStartInfo startInfo, ICollection<string> arguments)
        {
            try
            {
                string nupkgsDir = NupkgsDir;
                if (!Directory.Exists(nupkgsDir))
                    return;

                string fallbackDir = EnsureFallbackFolder(nupkgsDir, FallbackDir);
                RefreshGlobalPackages(nupkgsDir);

                string existing = startInfo.Environment.TryGetValue(FallbackVariable, out string? value) ? value ?? string.Empty : string.Empty;
                startInfo.EnvironmentVariables[FallbackVariable] = string.IsNullOrEmpty(existing) ?
                    fallbackDir :
                    fallbackDir + ";" + existing;

                bool userSetSource = false;
                foreach (string argument in arguments)
                {
                    if (argument.StartsWith("-p:" + SourceProperty, StringComparison.OrdinalIgnoreCase))
                        userSetSource = true;
                }

                if (!userSetSource)
                    arguments.Add("-p:" + SourceProperty + "=" + nupkgsDir);
            }
            catch (Exception e)
            {
                // The build still runs; it only fails for versions that are not on nuget.org.
                GD.PushWarning("Could not prepare the bundled NuGet packages: " + e.Message);
            }
        }

        /// <summary>
        /// The packages of a development build keep the same version string (<c>4.9.0-dev</c>) from build to build.
        /// NuGet copies them into the global packages folder once and then reuses that copy, so after an engine update
        /// the project would still compile against the old GodotSharp. This puts the bundled packages into the global
        /// packages folder in NuGet's own layout whenever the copy there is missing or differs (by hash) from the
        /// bundled file. Only exactly these packages and versions are replaced, so a later restore, also one from an
        /// IDE that never sees the editor's build arguments, finds the current assemblies.
        /// </summary>
        public static void RefreshGlobalPackages(string nupkgsDir)
        {
            string? globalPackages = GlobalPackagesFolder();
            if (globalPackages != null)
                EnsureFallbackFolder(nupkgsDir, globalPackages);
        }

        /// <summary>Called when the C# plugin starts, so an IDE or command line build after an engine update is current too.</summary>
        public static void RefreshOnStartup()
        {
            try
            {
                string nupkgsDir = NupkgsDir;
                if (Directory.Exists(nupkgsDir))
                {
                    // The fallback folder too, so that `dotnet build` and IDEs find Godot.NET.Sdk after the editor was
                    // started once with a C# project (see tools/godot-noa/prepare_nuget.sh), not only after a build.
                    EnsureFallbackFolder(nupkgsDir, FallbackDir);
                    RefreshGlobalPackages(nupkgsDir);
                }
            }
            catch (Exception e)
            {
                GD.PushWarning("Could not refresh the bundled NuGet packages: " + e.Message);
            }
        }

        // The folder NuGet restores packages into: NUGET_PACKAGES, else ~/.nuget/packages. A folder set in a
        // NuGet.Config (globalPackagesFolder) is not followed.
        private static string? GlobalPackagesFolder()
        {
            string? fromEnvironment = System.Environment.GetEnvironmentVariable("NUGET_PACKAGES");
            if (!string.IsNullOrWhiteSpace(fromEnvironment))
                return fromEnvironment;

            string home = System.Environment.GetFolderPath(System.Environment.SpecialFolder.UserProfile);
            return string.IsNullOrEmpty(home) ? null : Path.Combine(home, ".nuget", "packages");
        }

        /// <summary>
        /// Unpacks every .nupkg of <paramref name="nupkgsDir"/> into <paramref name="fallbackDir"/> using the folder
        /// layout NuGet reads (lower case id, version, nuspec, hash and metadata files). Packages that are already
        /// unpacked from the same file are left alone.
        /// </summary>
        public static string EnsureFallbackFolder(string nupkgsDir, string fallbackDir)
        {
            Directory.CreateDirectory(fallbackDir);

            foreach (string nupkg in Directory.GetFiles(nupkgsDir, "*.nupkg"))
            {
                byte[] data = File.ReadAllBytes(nupkg);
                string hash = Convert.ToBase64String(SHA512.HashData(data));

                string id;
                string version;
                using (var archive = new ZipArchive(new MemoryStream(data), ZipArchiveMode.Read))
                {
                    ZipArchiveEntry? nuspecEntry = null;
                    foreach (var entry in archive.Entries)
                    {
                        if (!entry.FullName.Contains('/') && entry.FullName.EndsWith(".nuspec", StringComparison.OrdinalIgnoreCase))
                            nuspecEntry = entry;
                    }

                    if (nuspecEntry == null)
                        continue;

                    string nuspec;
                    using (var reader = new StreamReader(nuspecEntry.Open()))
                        nuspec = reader.ReadToEnd();

                    var match = Regex.Match(nuspec, "<id>([^<]+)</id>.*?<version>([^<]+)</version>", RegexOptions.Singleline);
                    if (!match.Success)
                        continue;

                    id = match.Groups[1].Value.Trim().ToLowerInvariant();
                    version = match.Groups[2].Value.Trim().ToLowerInvariant();

                    string versionDir = Path.Combine(fallbackDir, id, version);
                    string hashFile = Path.Combine(versionDir, $"{id}.{version}.nupkg.sha512");

                    if (File.Exists(hashFile) && File.ReadAllText(hashFile) == hash)
                        continue;

                    if (Directory.Exists(versionDir))
                        Directory.Delete(versionDir, recursive: true);
                    Directory.CreateDirectory(versionDir);

                    archive.ExtractToDirectory(versionDir);

                    string unpackedNuspec = Path.Combine(versionDir, Path.GetFileName(nuspecEntry.FullName));
                    string wantedNuspec = Path.Combine(versionDir, id + ".nuspec");
                    if (!string.Equals(unpackedNuspec, wantedNuspec, StringComparison.Ordinal) && File.Exists(unpackedNuspec))
                        File.Move(unpackedNuspec, wantedNuspec, overwrite: true);

                    File.WriteAllBytes(Path.Combine(versionDir, $"{id}.{version}.nupkg"), data);
                    File.WriteAllText(Path.Combine(versionDir, $"{id}.{version}.nupkg.metadata"),
                        $"{{\"version\":2,\"contentHash\":\"{hash}\",\"source\":\"godot-bundled\"}}");
                    // The hash file is written last: it marks the folder as complete.
                    File.WriteAllText(hashFile, hash);
                }
            }

            return fallbackDir;
        }
    }
}
