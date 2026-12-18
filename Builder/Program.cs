using System;
using System.IO;
using System.Text;
using System.Threading;
using System.Windows.Forms;

[assembly: System.Reflection.AssemblyTitle("Spore Creatures Recomp Builder 1.0-r4")]
[assembly: System.Reflection.AssemblyProduct("Spore Creatures Recomp Builder 1.0-r4")]
[assembly: System.Reflection.AssemblyVersion("1.0.4.0")]
[assembly: System.Reflection.AssemblyFileVersion("1.0.4.0")]

namespace SporeBuilder
{
    internal static class Actions
    {
        internal static string Explain(Exception error, bool french)
        {
            var local = error as LocalError;
            if (local != null) return french ? local.French : local.Message;
            if (error is UnauthorizedAccessException)
                return french ? "Accès refusé au fichier ou dossier." : "Access to the file or folder was denied.";
            if (error is InvalidDataException || error is DecoderFallbackException || error is System.Xml.XmlException)
                return (french ? "Entrée invalide. " : "Invalid input. ") + error.Message;
            return error.Message;
        }
    }

    internal static class Program
    {
        [STAThread]
        private static int Main(string[] args)
        {
            AppContext.SetSwitch("Switch.System.IO.UseLegacyPathHandling", false);
            AppContext.SetSwitch("Switch.System.IO.BlockLongPaths", false);
            if (args.Length == 0 || (args.Length == 2 && args[0] == "--ui-smoke"))
            {
                Application.EnableVisualStyles();
                Application.SetCompatibleTextRenderingDefault(false);
                using (var form = new MainForm())
                {
                    if (args.Length == 2)
                        form.Shown += (sender, e) => form.BeginInvoke(new Action(async () =>
                        {
                            try { await form.Smoke(args[1]); }
                            catch (Exception ex) { File.WriteAllText(args[1] + ".error", ex.ToString()); Environment.ExitCode = 1; }
                            form.Close();
                        }));
                    Application.Run(form);
                }
                return Environment.ExitCode;
            }

            if (args.Length < 3 || args[0] != "--cli") return 64;
            bool isolated = args.Length > 3 && args[args.Length - 1] == "--isolated";
            if (isolated) Array.Resize(ref args, args.Length - 1);
            using (var log = new StreamWriter(args[2], false, Run.Utf8))
            {
                var run = new Run(CancellationToken.None, null, log);
                try
                {
                    string result;
                    switch (args[1])
                    {
                        case "prepare-hd":
                            if (args.Length != 3 && (args.Length != 4 || args[3] != "--atc")) return 64;
                            System.Collections.Generic.IDictionary<string,string> hdEnv;
                            using (PortablePipelines.PrepareHD(run, args.Length == 4, out hdEnv))
                                result = "HD tools ready";
                            break;
                        case "hd":
                            if (args.Length < 5 || args.Length > 7) return 64;
                            foreach (var flag in System.Linq.Enumerable.Skip(args,5))
                                if (flag != "--atc" && flag != "--cpu") return 64;
                            result = Game.Build(args[3], args[4], run, true, true,
                                Array.IndexOf(args,"--cpu",5) >= 0, Array.IndexOf(args,"--atc",5) >= 0);
                            break;
                        case "prepare":
                            if (args.Length != 3) return 64;
                            System.Collections.Generic.IDictionary<string,string> env;
                            using (PortablePipelines.PrepareGame(run, true, out env))
                                result = "Tools ready";
                            break;
                        case "validate-ipa":
                            if (args.Length != 4) return 64;
                            if (run.HashFile(args[3]) != Run.IpaSha)
                                throw new InvalidDataException("Unsupported Spore Creatures IPA.");
                            result = "Spore Creatures 1.0.1";
                            break;
                        case "apk":
                            if (args.Length != 5) return 64;
                            result = Game.Build(args[3], args[4], run, isolated);
                            break;
                        default: return 64;
                    }
                    run.Log("RESULT " + result);
                    return 0;
                }
                catch (Exception ex) { run.Log("ERROR " + Actions.Explain(ex, false)); run.Log(ex.ToString()); return 1; }
            }
        }
    }
}
