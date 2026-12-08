import { defineConfig, type Plugin } from 'vite';
import react from '@vitejs/plugin-react';
import { handleGateCommand } from './src/server/gate-command.ts';

/**
 * Middleware dev cho route `/api/gate-command`.
 *
 * Trong production route chay tren Cloudflare Pages Functions
 * (`functions/api/gate-command.ts`) — cung dung `handleGateCommand`.
 * Dev middleware nay chi de chay `pnpm dev` ma khong can deploy Worker.
 *
 * Bien moi truong doc tu `process.env` (server-side):
 *   MCP_WORKER_URL, ADMIN_TOKEN
 */
function gateCommandDevPlugin(): Plugin {
  return {
    name: 'spot-telemetry:gate-command-dev',
    configureServer(server) {
      server.middlewares.use('/api/gate-command', async (req, res, next) => {
        if (req.method !== 'POST') {
          // Tra 405 nhu Pages Function — tranh Vite fallback ve index.html.
          res.statusCode = 405;
          res.setHeader('content-type', 'application/json');
          res.end(
            JSON.stringify({ accepted: false, reason: 'Chi chap nhan POST.' })
          );
          return;
        }

        const chunks: Buffer[] = [];
        req.on('data', (chunk: Buffer) => chunks.push(chunk));
        req.on('end', () => {
          void (async () => {
            const raw = Buffer.concat(chunks).toString('utf8');
            const result = await handleGateCommand('POST', raw, {
              mcpWorkerUrl: process.env['MCP_WORKER_URL'],
              adminToken: process.env['ADMIN_TOKEN'],
            });
            res.statusCode = result.status;
            res.setHeader('content-type', 'application/json');
            res.end(JSON.stringify(result.body));
          })().catch((err: unknown) => {
            res.statusCode = 500;
            res.setHeader('content-type', 'application/json');
            res.end(
              JSON.stringify({
                accepted: false,
                reason: err instanceof Error ? err.message : 'Loi khong xac dinh.',
              })
            );
          });
        });
      });
    },
  };
}

export default defineConfig({
  plugins: [react(), gateCommandDevPlugin()],
  build: {
    outDir: 'dist',
  },
});
