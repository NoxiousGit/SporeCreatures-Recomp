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
        private static readonly Package Numpy = new Package("numpy-2.5.5",
            "https://files.pythonhosted.org/packages/45/74/bb9161943fb65caf24e4bb04c788f5c7815e6cb78ac595e7f46781033c82/numpy-2.5.5-cp313-cp313-win_amd64.whl", 12573354, "e0608d1585557b68dcb6a70a41654f7536567960afad79d91752d2863b242b68",
            new[] { "numpy/__init__.py" }, path => true, true, root => true);
        private static readonly Package OpenCV = new Package("opencv_python_headless-5.1.0.95",
            "https://files.pythonhosted.org/packages/26/d1/a52c8d8e1cecf86725930170dfba1c7c1f59674ac8f131e96583aa41433d/opencv_python_headless-5.1.0.95-cp37-abi3-win_amd64.whl", 47789463, "2fd11ce2e88feb28869ad5762a31546ce0062e7c55c130c425ccd3918a19e4fa",
            new[] { "cv2/__init__.py" }, path => true, true, root => true);
        private static readonly Package Ncnn = new Package("ncnn-1.0.20261020",
            "https://files.pythonhosted.org/packages/01/8d/6315718623d1d34b3eb00591fe405352e8a9cac3766926f07f33e384de25/ncnn-1.0.20261020-cp313-cp313-win_amd64.whl", 7103711, "6d7a6572d289d508f03f0fa490a2c6702f6d4efac56ead2d1c454a6d1e3e68c9",
            new[] { "ncnn/__init__.py" }, path => true, true, root => true);
        private static readonly Package RealEsrgan = new Package("realesrgan-0.2.5.0",
            "https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/realesrgan-ncnn-vulkan-20220424-windows.zip",
            45474481, "abc02804e17982a3be33675e4d471e91ea374e65b70167abc09e31acb412802d",
            new[] { "realesrgan-ncnn-vulkan.exe", "models/realesrgan-x4plus.param", "models/realesrgan-x4plus.bin" },
            path => path == "vcomp140.dll" || path == "vcomp140d.dll", true, root => true);
        private static readonly Package Compressonator = new Package("compressonator-4.5.52",
            "https://github.com/GPUOpen-Tools/compressonator/releases/download/V4.5.52/compressonatorcli-4.5.52-win64.zip",
            65898132, "49ca7c85e299fc104878aef82470d731a7c853cfb5facd879e9bc633fb48a444",
            new[] { "compressonatorcli.exe", "Qt5Core.dll", "Qt5Gui.dll", "qt.conf", "plugins/platforms/qwindows.dll" },
            path => true, false, root => true);

        internal void PrepareHD(bool atc)
        {
            var env = EnvironmentForTools;
            env["PATH"] = Environment.SystemDirectory + ";" + Environment.GetFolderPath(Environment.SpecialFolder.Windows);
            env["SPORE_BUILDER_PYTHON"] = Path.Combine(Resolve(Python, new string[0]), "python.exe");
            env["SPORE_BUILDER_PILLOW"] = Resolve(Pillow, new string[0]);
            env["HD_NUMPY"] = Resolve(Numpy, new string[0]);
            env["HD_OPENCV"] = Resolve(OpenCV, new string[0]);
            env["HD_NCNN"] = Resolve(Ncnn, new string[0]);
            env["HD_MODEL"] = Resolve(RealEsrgan, new string[0]);
            env["HD_ATC"] = atc ? Resolve(Compressonator, new string[0]) : "";
            env["HD_CACHE"] = Path.Combine(Root,"hd");
        }

        internal void PrepareGame()
        {
            GhidraHome = ResolveGhidra();
            EnvironmentForTools["SPORE_BUILDER_GHIDRA"] = GhidraHome;
            EnvironmentForTools["SPORE_BUILDER_PYTHON"] = Path.Combine(Resolve(Python, new string[0]), "python.exe");
            EnvironmentForTools["SPORE_BUILDER_PILLOW"] = Resolve(Pillow, new string[0]);
        }
    }
}
