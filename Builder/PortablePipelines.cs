using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Web.Script.Serialization;
using System.Security.Cryptography;
using System.Text;
using PortableAndroid;

namespace SporeBuilder
{
    internal static class PortablePipelines
    {
        internal static readonly string Home = AppDomain.CurrentDomain.BaseDirectory;
        internal static readonly string LegacyCacheRoot = Path.Combine(Home, "portable-cache");
        internal static readonly string CacheRoot = SelectCacheRoot();

        private static string SelectCacheRoot()
        {
            string configured = Environment.GetEnvironmentVariable("SPORE_BUILDER_CACHE_ROOT");
            if (!string.IsNullOrWhiteSpace(configured))
            {
                string requested = Path.GetFullPath(configured);
                if (requested.Length > 75) throw new PathTooLongException("SPORE_BUILDER_CACHE_ROOT must be a short absolute path.");
                return requested;
            }
            if (LegacyCacheRoot.Length <= 55) return LegacyCacheRoot;
            string local = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
            using (var sha = SHA256.Create())
            {
                string id = BitConverter.ToString(sha.ComputeHash(Encoding.UTF8.GetBytes(Home.ToUpperInvariant()))).Replace("-", "").Substring(0, 16).ToLowerInvariant();
                string path = Path.Combine(local, "SporeRecomp", id);
                if (path.Length > 75) throw new PathTooLongException("Local application data path is too long for Android tools. Use a shorter Windows user profile or move the Builder to a short writable folder.");
                return path;
            }
        }

        private static ToolCache Cache(Run run, bool isolated)
        {
            return new ToolCache(CacheRoot, isolated, new ToolSession(run.Token, run.Log, (phase, name, done, total) =>
            {
                switch (phase)
                {
                    case "CHECK": run.Step(done, total, "Vérification · " + name, "Checking · " + name); break;
                    case "DOWNLOAD": run.Step(done, total, "Téléchargement · " + name, "Downloading · " + name, true); break;
                    case "EXTRACT": run.Step(done, total, "Extraction · " + name, "Extracting · " + name, true); break;
                    case "BUILD": run.Step(done, total, "Compilation Android · " + done + "/" + total, name); break;
                }
            }));
        }

        private static IDictionary<string, string> AndroidEnvironment(ToolCache cache)
        {
            string key = cache.EnsureKey();
            var env = new Dictionary<string, string>(cache.EnvironmentForTools)
            {
                { "SPORE_BUILDER_JAVA", Path.Combine(cache.Jdk, "bin", "java.exe") },
                { "SPORE_BUILDER_BUILD_TOOLS", cache.AndroidTools },
                { "SPORE_BUILDER_ANDROID_JAR", cache.AndroidJar },
                { "SPORE_BUILDER_NDK", cache.AndroidNdk },
                { "SPORE_BUILDER_KEYSTORE", key },
            };
            return env;
        }

        internal static IDisposable PrepareHD(Run run, bool atc, out IDictionary<string,string> environment)
        {
            var cache = Cache(run, true);
            var guard = cache.Lock();
            try
            {
                cache.PrepareHD(atc);
                environment = cache.EnvironmentForTools;
                cache.Measure();
                return guard;
            }
            catch { guard.Dispose(); throw; }
        }

        internal static IDisposable PrepareGame(Run run, bool isolated, out IDictionary<string, string> environment)
        {
            var cache = Cache(run, isolated);
            var guard = cache.Lock();
            try
            {
                cache.Prepare(false);
                cache.PrepareGame();
                environment = AndroidEnvironment(cache);
                cache.Measure();
                return guard;
            }
            catch { guard.Dispose(); throw; }
        }
    }
}
