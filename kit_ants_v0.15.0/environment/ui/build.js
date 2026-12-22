// Run by the Dockerfile: bundles the code editor and copies the video encoder into public/.
import fs from 'node:fs';
import {buildSync} from 'esbuild';

buildSync({entryPoints:['editor.js'],bundle:true,format:'esm',platform:'browser',minify:true,outfile:'public/editor.js'});
fs.copyFileSync(new URL(import.meta.resolve('h264-mp4-encoder/embuild/dist/h264-mp4-encoder.web.js')),'public/mp4-encoder.js');
