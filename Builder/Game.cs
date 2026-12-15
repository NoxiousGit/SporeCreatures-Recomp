using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text.RegularExpressions;
using System.Threading;

namespace SporeBuilder
{
    internal static class Game
    {
        private static readonly string[] HdFrench = { "Extraction de l’IPA", "Restauration x4", "Raccords du terrain", "Atlas et transparence", "Décors et raccords", "Assemblage du pack" };
        private static readonly string[] HdEnglish = { "Extracting IPA", "Restoring at 4x", "Matching terrain edges", "Atlas and alpha", "Scenery and seams", "Packaging HD" };
        private static readonly string[] French = {
            "Vérification de l’IPA", "Vérification des sources et des outils", "Export Ghidra du P-code",
            "Traduction vers LLVM et contrôle AOT", "Compilation ARM64", "Compilation et liaison du runtime",
            "Compilation du launcher et signature", "APK et empreintes vérifiés"
        };
        private static readonly string[] English = {
            "Checking the IPA", "Checking sources and tools", "Exporting Ghidra P-code",
            "Lowering to LLVM and checking AOT", "Compiling ARM64", "Compiling and linking the runtime",
            "Compiling launcher and signing APK", "APK and hashes verified"
        };

        internal static string Build(string ipa, string destination, Run run, bool isolated = false, bool hd = false, bool cpu = false, bool atc = false)
        {
            Report(0, run);
            string source = Path.GetFullPath(ipa);
            if (!Path.GetExtension(source).Equals(".ipa", StringComparison.OrdinalIgnoreCase))
                throw new LocalError("Sélectionnez l’IPA 1.0.1.", "Select the 1.0.1 IPA.");
            string hash = run.HashFile(source);
            run.Log("IPA SHA-256 " + hash);
            if (hash != Run.IpaSha)
                throw new LocalError("Cette IPA ne correspond pas à la copie 1.0.1 prise en charge.",
                    "This IPA differs from the supported 1.0.1 input.");

            string recipe = 
                Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "native-kit", "recipe.json");
            recipe = PipelineTools.RequiredFile(recipe, "SPORE_BUILDER_AUTHORIZED_RECIPE");
            string worker = PipelineTools.RequiredFile(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "native-kit", "worker", "GameBuild.py"), "GameBuild.py");
            IDictionary<string, string> environment;
            if (hd)
            {
                worker = PipelineTools.RequiredFile(Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"hd","pack.py"), "HD recipe");
                using (PortablePipelines.PrepareHD(run, atc, out environment))
                {
                    environment["HD_BACKEND"] = cpu ? "cpu" : "auto";
                    return RunWorker(source, hash, destination, recipe, worker, environment, run, true);
                }
            }
            using (PortablePipelines.PrepareGame(run, true, out environment))
            {
                environment["SPORE_BUILDER_CHECKPOINTS"] = Path.Combine(PortablePipelines.CacheRoot, "cp");
                return RunWorker(source, hash, destination, recipe, worker, environment, run);
            }
        }

        private static string RunWorker(string source, string hash, string destination, string recipe, string worker,
            IDictionary<string, string> environment, Run run, bool hd = false)
        {
            string python = environment["SPORE_BUILDER_PYTHON"];
            string builder = Assembly.GetExecutingAssembly().Location;
            string root = Path.GetFullPath(destination);
            Directory.CreateDirectory(root);
            Run.RequireRegular(root);
            string id = Guid.NewGuid().ToString("N");
            // Keep the transient tool paths short enough for older Windows SDK tools.
            string work = Path.Combine(PortablePipelines.CacheRoot, "w", id.Substring(0, 12));
            Directory.CreateDirectory(work);
            string folder;
            try
            {
                string result = Path.Combine(work, "result");
                PipelineTools.ExecuteWorker(python, work, run, line =>
                {
                    Match phase = Regex.Match(line, @"\APHASE\t([1-6])\z");
                    if (phase.Success)
                    {
                        try {
                            int i = int.Parse(phase.Groups[1].Value);
                            if (hd) run.Step(i, 7, HdFrench[i-1], HdEnglish[i-1]);
                            else Report(i, run);
                        }
                        catch (OperationCanceledException) { }
                    }
                }, environment, "-X", "utf8", "-I", "-B", worker, recipe, source, result, "--builder", builder);
                folder = run.Publish(root, hd ? "hd" : "android-apk", hash + "|" + id, stage =>
                {
                    foreach (string name in hd ? new[] { "SporeCreatures-HD-1.0.zip", "hd-receipt.json" } : new[] { "SporeCreatures-Android.apk", "native-receipt.json" })
                    {
                        CopyResult(Path.Combine(result, name), Path.Combine(stage, name), run);
                    }
                });
            }
            finally
            {
                for (int attempt = 0; Directory.Exists(work); attempt++)
                {
                    try { Directory.Delete(work, true); }
                    catch (IOException error)
                    {
                        if (attempt < 9) { Thread.Sleep(150); continue; }
                        run.Log("Private temporary files could not be removed: " + work + " | " + error.Message);
                        break;
                    }
                }
            }
            if (hd) run.Step(7,7,"Pack HD vérifié","HD pack verified"); else Report(7, run);
            return Path.Combine(folder, hd ? "SporeCreatures-HD-1.0.zip" : "SporeCreatures-Android.apk");
        }

        internal static void CopyResult(string original, string copy, Run run)
        {
            File.Copy(original, copy, false);
            if (run.HashFile(original) != run.HashFile(copy))
                throw new IOException("Output copy verification failed: " + Path.GetFileName(original));
        }

        private static void Report(int phase, Run run)
        { run.Step(phase, English.Length - 1, French[phase], English[phase]); }
    }
}
