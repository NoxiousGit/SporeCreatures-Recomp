# Verified Windows archives

See Builder/portable/ToolCache.cs and Builder/DependencyProfiles.cs for the exact publisher URLs and verification rules. The installer checks the full digest before extraction.

| Package | Bytes | SHA-256 |
|---|---:|---|
| jdk25 | 141295462 | 849d380ab0a64d9098e7d3a2de28beb73841c3b255c8284f019ccd8748c5eb5b |
| build-tools-36.0.0 | 58699878 | aa1095cb14d83e483818a748a2c06faaeb8e601561b06a356a119a1b2ca280d3 |
| platform-36.1 | 66270841 | 265e9aa7d8db6abe7ad1696085d5d62784b341084c625de46db530970b1e806d |
| ndk-r29-arm64 | 833850862 | 4f83a1a87ea0d33ae2b43812ce27b768be949bc78acf90b955134d19e3068f1c |
| ghidra-12.2 | 569712708 | 2c2cd776db3c1f6a097ba418922378ac3649cadd5e844a6f5f088ae628a7be67 |
| python-3.13.15 | 11009825 | d1f04d990aee1253d8569e8e5104e30fa9f5fa830899f14843448872d936a2cf |
| pillow-12.3.0-cp313 | 7239691 | 1cca606cd25738df4ed873d5ad46bbdb3d83b5cbca291f6b4ff13a4df6b0bbe8 |
| numpy-2.5.5 | 12573354 | e0608d1585557b68dcb6a70a41654f7536567960afad79d91752d2863b242b68 |
| opencv_python_headless-5.1.0.95 | 47789463 | 2fd11ce2e88feb28869ad5762a31546ce0062e7c55c130c425ccd3918a19e4fa |
| ncnn-1.0.20261020 | 7103711 | 6d7a6572d289d508f03f0fa490a2c6702f6d4efac56ead2d1c454a6d1e3e68c9 |
| realesrgan-0.2.5.0 | 45474481 | abc02804e17982a3be33675e4d471e91ea374e65b70167abc09e31acb412802d |
| compressonator-4.5.52 | 65898132 | 49ca7c85e299fc104878aef82470d731a7c853cfb5facd879e9bc633fb48a444 |

The APK uses the first seven packages. HD shares Python and Pillow and adds NumPy, OpenCV, ncnn and the [official Windows release](https://github.com/xinntao/Real-ESRGAN/releases/tag/v0.2.5.0). Only ATC needs Compressonator. Builder/hd/inference.py additionally pins the x4plus parameters, weights and executable. Packages stay in the local cache under their respective terms.
