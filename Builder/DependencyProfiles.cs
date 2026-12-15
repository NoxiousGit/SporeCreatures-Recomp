using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using Microsoft.Win32;

namespace PortableAndroid
{
    internal sealed partial class ToolCache
    {
        private static readonly Package Python = new Package("python-3.13.15",
            "https://www.python.org/ftp/python/3.13.15/python-3.13.15-embed-amd64.zip",
            11009825, "d1f04d990aee1253d8569e8e5104e30fa9f5fa830899f14843448872d936a2cf",
            new[] { "python.exe", "python313.dll" }, path => path != "pythonw.exe", true, root => true);
        private static readonly Package Pillow = new Package("pillow-12.3.0-cp313",
            "https://files.pythonhosted.org/packages/a6/9b/7a58e61d62be561da3a356fe2384d4059a6345fc130e23ef1c36a5b81d24/pillow-12.3.0-cp313-cp313-win_amd64.whl",
            7239691, "1cca606cd25738df4ed873d5ad46bbdb3d83b5cbca291f6b4ff13a4df6b0bbe8",
            new[] { "PIL/__init__.py", "PIL/_imaging.cp313-win_amd64.pyd" }, path => true, true, root => true);
        internal void PrepareGame()
        {
            GhidraHome = ResolveGhidra();
            EnvironmentForTools["SPORE_BUILDER_GHIDRA"] = GhidraHome;
            EnvironmentForTools["SPORE_BUILDER_PYTHON"] = Path.Combine(Resolve(Python, new string[0]), "python.exe");
            EnvironmentForTools["SPORE_BUILDER_PILLOW"] = Resolve(Pillow, new string[0]);
        }
    }
}
