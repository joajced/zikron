import { defineConfig, type Plugin } from 'vite';
import { mkdirSync, readFileSync, readdirSync, writeFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { gunzipSync } from 'node:zlib';
import { svelte } from '@sveltejs/vite-plugin-svelte';
import { functionsMixins } from 'vite-plugin-functions-mixins';

function notoEmojiAssets(): Plugin {
  const directory = resolve('src/assets/noto-emoji');
  const artwork: Record<string, string> = JSON.parse(
    gunzipSync(readFileSync(resolve(directory, 'artwork.json.gz'))).toString('utf8')
  );

  return {
    name: 'noto-emoji-assets',
    configureServer(server) {
      server.middlewares.use('/emoji', (request, response, next) => {
        const filename = request.url?.split('?')[0].slice(1) ?? '';
        if (!Object.hasOwn(artwork, filename)) return next();
        response.setHeader('Content-Type', 'image/svg+xml');
        response.end(artwork[filename]);
      });
    },
    writeBundle(output) {
      if (!output.dir) throw new Error('Expected a frontend output directory');
      const destination = resolve(output.dir, 'emoji');
      mkdirSync(destination, { recursive: true });
      for (const [filename, source] of Object.entries(artwork)) {
        writeFileSync(resolve(destination, filename), source);
      }
      for (const filename of readdirSync(directory).filter(name => name.startsWith('LICENSE-'))) {
        writeFileSync(resolve(destination, filename), readFileSync(resolve(directory, filename)));
      }
      console.log(`Packaged ${Object.keys(artwork).length} Noto Emoji SVGs`);
    }
  };
}

export default defineConfig({
  plugins: [svelte(), functionsMixins({ deps: ['m3-svelte'] }), notoEmojiAssets()]
});
