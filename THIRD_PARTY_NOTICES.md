# Third-Party Notices

This application's own source is covered by the root `LICENSE`. The notices
below cover the compiled components linked into the binary or shipped beside it,
and the speech, cleanup and writing models downloaded on demand under their own
licenses.
No model weights are bundled inside the application.

## Models Downloaded on Demand

Each GGUF below was converted by the repository named beside it, repackaging
the upstream weights and storing them at reduced numeric precision (`Q8_0`); no
speech model was retrained or fine-tuned by Hex. If you already have other
models installed in Hex's shared local `models/` directory, this app can read
them in place without copying or modifying them; see
https://github.com/anomalyco/hex/blob/dev/THIRD_PARTY_NOTICES.md for notices
covering additional models downloaded by Hex.

### Parakeet Unified English 0.6B

NVIDIA's Parakeet Unified English 0.6B (`nvidia/parakeet-unified-en-0.6b`),
converted to GGUF and quantized by handy-computer. NVIDIA Open Model License.
Downloaded on demand as `parakeet-unified-en-0.6b-Q8_0.gguf` from
https://huggingface.co/handy-computer/parakeet-unified-en-0.6b-gguf/tree/7e948f21b7bdbac698d3318db9d350f1096f3b6c.

License: https://www.nvidia.com/en-us/agreements/enterprise-software/nvidia-open-model-license/

### Cohere Transcribe 2.0

Cohere's Cohere Transcribe 2.0 (`CohereLabs/cohere-transcribe-2.0`), converted
to GGUF and quantized by handy-computer. Apache License 2.0. Downloaded on
demand as `cohere-transcribe-2.0-Q8_0.gguf` from
https://huggingface.co/handy-computer/cohere-transcribe-2.0-gguf/tree/c5ee570b152bafdede71a08da15a10526d889209.

License: https://www.apache.org/licenses/LICENSE-2.0

### Cleanup Tagger

Hex's cleanup tagger (`CleanupTaggerV3.1`) is fine-tuned from Answer.AI's
ModernBERT (`ModernBERT-base`,
https://huggingface.co/answerdotai/ModernBERT-base), licensed under the Apache
License 2.0. Downloaded on demand as `HexCleanupTagger-3-macos.zip` from
https://github.com/anomalyco/hex/releases/tag/model-cleanup-tagger-3 when Smart
Cleanup is enabled.

License: https://www.apache.org/licenses/LICENSE-2.0

### Qwen3.5 4B and 2B

Alibaba Cloud's Qwen3.5 (`Qwen/Qwen3.5-4B`, `Qwen/Qwen3.5-2B`), converted to
GGUF and quantized (`Q4_K_M`) by Unsloth. Apache License 2.0. Downloaded only
when picked as the writing model, as `Qwen3.5-4B-Q4_K_M.gguf` from
https://huggingface.co/unsloth/Qwen3.5-4B-MTP-GGUF/tree/86835bf9949e4d14d6860f7910b1340ad4f271a9
or `Qwen3.5-2B-Q4_K_M.gguf` from
https://huggingface.co/unsloth/Qwen3.5-2B-MTP-GGUF/tree/e05864f8066d874d5f85aaff007ae57a2a7d1efe.

License: https://www.apache.org/licenses/LICENSE-2.0

## Word Lists

The lists of ordinary English words and names in `src/words/common.blood` come
from SCOWL 2020.12.07 (http://wordlist.aspell.net):

> Copyright 2000-2018 by Kevin Atkinson
>
> Permission to use, copy, modify, distribute and sell these word lists, the
> associated scripts, the output created from the scripts, and its documentation
> for any purpose is hereby granted without fee, provided that the above
> copyright notice appears in all copies and that both that copyright notice and
> this permission notice appear in supporting documentation. Kevin Atkinson makes
> no representations about the suitability of this array for any purpose. It is
> provided "as is" without express or implied warranty.

## Bundled Fonts

### Geist

Orphic is set in Geist (https://github.com/vercel/geist-font): Regular, Medium and
SemiBold as released (v1.10.0), and small faces cut from its variable font by
`scripts/geist-fonts.py`. Copyright 2026 The Geist Project Authors, SIL Open Font
License 1.1. The full license is bundled beside the faces as `Geist-LICENSE.txt`.

### Lucide

Orphic's icons are Lucide's (https://github.com/lucide-icons/lucide), cut from the font
in `lucide-static` 1.97.0 by `scripts/icon-font.py`, which also fills a few of them.
Copyright 2026 Lucide Icons and Contributors, ISC License; some of the icons come from
Feather, copyright 2013-present Cole Bemis, MIT License. Both licenses are bundled
beside the font as `LICENSE.txt`.

## Compiled Components

### Blood Standard Library and Packages

The Blood runtime, standard library, and shared packages (`abi`, `bsqlite`,
`release`, `ui`, `verify`) are compiled into the application.

```text
MIT License

Copyright (c) 2026 Anomaly

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

### transcribe.cpp

`transcribe.cpp` 0.6.0 (`7e3eca5`, https://github.com/anomalyco/transcribe.cpp)
is statically linked as the local speech inference engine (`libtranscribe.a`
and `libggml*.a`). It vendors `ggml`, `miniz`, and `Silero VAD` runtime code,
whose MIT notices are reproduced below.

```text
MIT License

Copyright (c) 2026 The transcribe.cpp authors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

### llama.cpp

Writing models run in `llama-server`, an unmodified release build of llama.cpp
(`b13729`, https://github.com/ggml-org/llama.cpp) shipped beside the app with
its libraries. MIT License, Copyright (c) 2023-2026 The ggml authors; the text
is the same as ggml's below.

Its Windows build comes with the LLVM OpenMP runtime (`libomp.dll`), under the
Apache License 2.0 with LLVM Exceptions. The text is included as
`LICENSE-LLVM-OpenMP`.

### OpenSSL (Linux packages)

The Linux packages bring `libssl` and `libcrypto` from OpenSSL 3
(https://www.openssl.org/), which llama.cpp's build needs to start.

Copyright (c) 1998-2025 The OpenSSL Project Authors. Copyright (c) 1995-1998
Eric A. Young, Tim J. Hudson. Apache License 2.0. The text is included as
`lib/orphic/polish/LICENSE-OpenSSL`.

### ggml (via transcribe.cpp)

```text
MIT License

Copyright (c) 2023-2026 The ggml authors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

### miniz (via transcribe.cpp)

```text
Copyright 2013-2014 RAD Game Tools and Valve Software
Copyright 2010-2014 Rich Geldreich and Tenacious Software LLC

All Rights Reserved.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
```

### Silero VAD runtime code (via transcribe.cpp)

Offline segmentation in `transcribe.cpp` is translated from `silero-vad`
6.2.3 (`utils_vad.py`).

```text
MIT License

Copyright (c) 2020-present Silero Team

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

### Inno Setup (Windows installer)

The Windows installer and uninstaller are made with Inno Setup 7.1.1 (https://jrsoftware.org/).

```text
Inno Setup License
==================

Except where otherwise noted, all of the documentation and software included in the Inno
Setup package is copyrighted by Jordan Russell.

Copyright (C) 1997-2026 Jordan Russell. All rights reserved.
Portions Copyright (C) 2000-2026 Martijn Laan. All rights reserved.

This software is provided "as-is," without any express or implied warranty. In no event shall
the author be held liable for any damages arising from the use of this software.

Permission is granted to anyone to use this software for any purpose, including commercial
applications, and to alter and redistribute it, provided that the following conditions are met:

1. All redistributions of source code files must retain all copyright notices that are currently
   in place, and this list of conditions without modification.

2. All redistributions in binary form must retain all occurrences of the above copyright notice
   and web site addresses that are currently in place (for example, in the About boxes).

3. The origin of this software must not be misrepresented; you must not claim that you wrote
   the original software. If you use this software to distribute a product, an acknowledgment
   in the product documentation would be appreciated but is not required.

4. Modified versions in source or binary form must be plainly marked as such, and must not
   be misrepresented as being the original software.


Jordan Russell
jr-2020 AT jrsoftware.org
https://jrsoftware.org/
```
