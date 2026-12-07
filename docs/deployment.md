# Hướng dẫn Triển khai (Deployment Guide)

1. **Database:** Chạy `contracts/database/schema.sql` trong Supabase SQL Editor.
2. **MQTT Bridge (`services/mqtt-bridge`):** Cấu hình `.env` từ `.env.example` (điền thông tin MQTT Server riêng + Supabase Service Role Key) và chạy worker.
3. **MCP Server (`services/mcp-worker`):** Deploy lên Cloudflare Workers bằng `wrangler deploy`.
4. **Web User & Web Admin (`apps/web-user`, `apps/web-admin`):** Deploy lên Cloudflare Pages hoặc Vercel.
5. **Mobile App (`apps/mobile`):** Build Android APK / iOS bằng Expo EAS hoặc Flutter CLI.
