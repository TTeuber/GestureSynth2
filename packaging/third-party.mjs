// Writes THIRD-PARTY.md: everything built into the plugin that someone else made, with
// its licence. Run it after changing a dependency:  node packaging/third-party.mjs build
import { readFileSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = join(dirname(fileURLToPath(import.meta.url)), '..');
const deps = join(process.argv[2] ?? join(root, 'build'), '_deps');
const juce = join(deps, 'juce-src/modules');
const clap = join(deps, 'clap-juce-extensions-src');

const list = [
  ['CLAP', 'the CLAP plugin format', 'MIT', join(clap, 'clap-libs/clap/LICENSE')],
  ['CLAP helpers', 'the CLAP plugin format', 'MIT', join(clap, 'clap-libs/clap-helpers/LICENSE')],
  ['clap-juce-extensions', 'the CLAP version of the plugin', 'MIT', join(clap, 'LICENSE.md')],
  ['VST 3 SDK', 'the VST3 version of the plugin', 'MIT', join(juce, 'juce_audio_processors_headless/format_types/VST3_SDK/LICENSE.txt')],
  ['AudioUnit SDK', 'the AU version of the plugin', 'Apache-2.0', join(juce, 'juce_audio_plugin_client/AU/AudioUnitSDK/LICENSE.txt')],
  ['Geist', 'the typeface', 'SIL OFL 1.1', join(root, 'ui/node_modules/@fontsource-variable/geist/LICENSE')],
  ['WebView2 loader', 'the window, on Windows', 'BSD-3-Clause', 'webview2'],
  ['HarfBuzz', 'part of JUCE', 'MIT', join(juce, 'juce_graphics/fonts/harfbuzz/COPYING')],
  ['SheenBidi', 'part of JUCE', 'Apache-2.0', join(juce, 'juce_graphics/unicode/sheenbidi/LICENSE')],
  ['LunaSVG', 'part of JUCE', 'MIT', join(juce, 'juce_graphics/drawables/lunasvg/LICENSE')],
  ['PlutoVG', 'part of JUCE', 'MIT', join(juce, 'juce_graphics/drawables/lunasvg/plutovg/LICENSE')],
  ['libpng', 'part of JUCE', 'libpng-2.0', join(juce, 'juce_graphics/image_formats/pnglib/LICENSE')],
  ['jpeglib', 'part of JUCE', 'IJG', 'jpeg'],
  ['zlib', 'part of JUCE', 'zlib', join(juce, 'juce_core/zip/zlib/LICENSE')],
];

const written = {
  jpeg: 'This software is based in part on the work of the Independent JPEG Group.',
  webview2: `Copyright (C) Microsoft Corporation. All rights reserved.

Redistribution and use in source and binary forms, with or without modification, are
permitted provided that the following conditions are met:

   * Redistributions of source code must retain the above copyright notice, this list of
     conditions and the following disclaimer.
   * Redistributions in binary form must reproduce the above copyright notice, this list of
     conditions and the following disclaimer in the documentation and/or other materials
     provided with the distribution.
   * The name of Microsoft Corporation, or the names of its contributors may not be used to
     endorse or promote products derived from this software without specific prior written
     permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS
OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR
TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE,
EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.`,
};
const licence = (from) => (written[from] ?? readFileSync(from, 'utf8')).replace(/\r/g, '').replace(/[ \t]+$/gm, '').trim();

let out = `# Third-party parts

Gesture Synth 2 is built with [JUCE](https://juce.com), used under the JUCE licence, not the
AGPL. It also contains the parts below. None of them is under the GPL, LGPL or AGPL.

| Part | Used for | Licence |
| --- | --- | --- |
${list.map(([name, use, kind]) => `| ${name} | ${use} | ${kind} |`).join('\n')}

VST is a registered trademark of Steinberg Media Technologies GmbH.
`;
for (const [name, , , from] of list) out += `\n## ${name}\n\n\`\`\`\n${licence(from)}\n\`\`\`\n`;
writeFileSync(join(root, 'THIRD-PARTY.md'), out);
console.log(`THIRD-PARTY.md: ${list.length} parts`);
