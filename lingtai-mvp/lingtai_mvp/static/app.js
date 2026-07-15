/* LingTaiWorkspace browser client: no framework or external network calls. */
(() => {
  "use strict";
  const copy = {
    en: { isolatedMvp: "Isolated GUI MVP", workspace: "Workspace", conversations: "Conversations", searchChats: "Search conversations", localWorkspace: "Local workspace", writeMessage: "Write a message…", enterToSend: "Enter to send", bridgeLocalOnly: "Bridge is local-only", liveContext: "Live context", taskCard: "Task Card", updated: "Updated", connection: "Connection", bridgeStatus: "Bridge status", discoveredTools: "Discovered tools", localEntry: "Local file entry", documentHint: "Send an existing document", fileDescription: "Use an absolute path to attach a document through the MCP. LingTai never copies or deletes it.", absolutePath: "Absolute local path", browserPathNote: "A browser file picker may hide the absolute path; paste it here for real mode.", nativeFuture: "Native Telegram desktop integration", nativeFutureDetail: "Future work — this isolated web MVP does not change the C++ client.", running: "Running", ready: "Ready", done: "Done", offline: "Offline", noMessages: "No messages yet", noConversation: "Choose a conversation", noTask: "No Task Card data returned", sent: "Sent", attachPath: "Attach a local path", fileSelected: "Selected in browser — paste its absolute path below", mcpError: "MCP error" },
    zh: { isolatedMvp: "隔离 GUI MVP", workspace: "工作区", conversations: "会话", searchChats: "搜索会话", localWorkspace: "本地工作区", writeMessage: "写消息…", enterToSend: "按 Enter 发送", bridgeLocalOnly: "桥接仅限本机", liveContext: "实时上下文", taskCard: "任务卡片", updated: "更新于", connection: "连接", bridgeStatus: "桥接状态", discoveredTools: "已发现工具", localEntry: "本地文件入口", documentHint: "发送已有文档", fileDescription: "使用绝对路径通过 MCP 附加文档。LingTai 不会复制或删除文件。", absolutePath: "本地绝对路径", browserPathNote: "浏览器可能隐藏绝对路径；真实模式请在此粘贴。", nativeFuture: "原生 Telegram 桌面集成", nativeFutureDetail: "未来工作——此隔离 Web MVP 不会修改 C++ 客户端。", running: "运行中", ready: "就绪", done: "完成", offline: "离线", noMessages: "暂无消息", noConversation: "选择一个会话", noTask: "没有返回任务卡片数据", sent: "已发送", attachPath: "附加本地路径", fileSelected: "已在浏览器选择——请在下方粘贴绝对路径", mcpError: "MCP 错误" },
    wen: { isolatedMvp: "隔離圖形試作", workspace: "工作閣", conversations: "諸會", searchChats: "尋會", localWorkspace: "本機工作閣", writeMessage: "書訊…", enterToSend: "按回車以發", bridgeLocalOnly: "橋僅繫本機", liveContext: "時下情勢", taskCard: "事務牘", updated: "新於", connection: "相接", bridgeStatus: "橋之情", discoveredTools: "所見之器", localEntry: "本地文牘", documentHint: "附既存文牘", fileDescription: "以絕對徑附文牘於 MCP；LingTai 不抄亦不刪。", absolutePath: "本地絕對徑", browserPathNote: "瀏覽器或匿徑；實用時請貼於此。", nativeFuture: "Telegram 原生桌面相接", nativeFutureDetail: "後事也——此 Web 試作不改 C++ 客戶端。", running: "行", ready: "備", done: "成", offline: "離", noMessages: "尚無訊", noConversation: "請擇一會", noTask: "未得事務牘", sent: "已發", attachPath: "附本地徑", fileSelected: "瀏覽器已擇——請貼絕對徑", mcpError: "MCP 之誤" }
  };
  const state = { lang: "en", status: null, conversations: [], selected: null, messages: [], taskCard: null, fileName: "" };
  const $ = (selector) => document.querySelector(selector);
  const tr = (key) => (copy[state.lang] && copy[state.lang][key]) || copy.en[key] || key;
  const escapeHtml = (value) => String(value ?? "").replace(/[&<>'"]/g, (char) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", "'": "&#39;", '"': "&quot;" }[char]));
  const api = async (path, options) => {
    const response = await fetch(path, options);
    const value = await response.json();
    if (!response.ok) throw new Error(value.error || `HTTP ${response.status}`);
    return value;
  };
  function applyLanguage() {
    document.querySelectorAll("[data-i18n]").forEach((node) => { node.textContent = tr(node.dataset.i18n); });
    document.querySelectorAll("[data-i18n-placeholder]").forEach((node) => { node.placeholder = tr(node.dataset.i18nPlaceholder); });
    document.querySelectorAll(".language").forEach((node) => node.classList.toggle("active", node.dataset.lang === state.lang));
    renderAll();
  }
  function setStatus(value) {
    state.status = value;
    const pill = $("#status-pill");
    const connection = value && value.connection;
    pill.className = `status-pill ${connection === "offline" ? "offline" : connection === "connected" ? "real" : "demo"}`;
    $("#status-label").textContent = value?.label || tr("offline");
    $("#connection-title").textContent = value?.label || tr("offline");
    $("#connection-detail").textContent = value?.mcp?.error || value?.mcp?.note || (connection === "connected" ? "MCP initialize handshake complete." : "Bridge is not connected.");
    const tools = value?.tools || [];
    $("#tool-chips").innerHTML = tools.length ? tools.map((tool) => `<span class="tool-chip">${escapeHtml(tool)}</span>`).join("") : `<span class="tool-chip">${escapeHtml(tr("offline"))}</span>`;
  }
  function renderConversations() {
    const filter = $("#conversation-filter").value.toLowerCase().trim();
    const list = state.conversations.filter((item) => `${item.title} ${item.handle} ${item.preview}`.toLowerCase().includes(filter));
    $("#conversation-list").innerHTML = list.map((item) => `<button class="conversation-item ${item.chat_id === state.selected ? "selected" : ""}" data-chat-id="${item.chat_id}"><span class="avatar" style="--avatar:${escapeHtml(item.accent || "#5b8def")}">${escapeHtml(item.avatar || "TG")}</span><span class="conversation-body"><span class="conversation-title-row"><span class="conversation-title">${escapeHtml(item.title)}</span>${item.online ? '<i class="online-indicator"></i>' : ""}</span><span class="conversation-preview">${escapeHtml(item.preview || "")}</span></span><span class="conversation-time">${escapeHtml(item.time || "")}${item.unread ? `<span class="unread">${item.unread}</span>` : ""}</span></button>`).join("") || `<div class="empty-state">${escapeHtml(tr("noConversation"))}</div>`;
    document.querySelectorAll(".conversation-item").forEach((button) => button.addEventListener("click", () => selectConversation(Number(button.dataset.chatId))));
  }
  function renderHeader() {
    const item = state.conversations.find((entry) => entry.chat_id === state.selected);
    if (!item) { $("#chat-header").innerHTML = `<span class="muted">${escapeHtml(tr("noConversation"))}</span>`; return; }
    $("#chat-header").innerHTML = `<span class="avatar" style="--avatar:${escapeHtml(item.accent || "#5b8def")}">${escapeHtml(item.avatar || "TG")}</span><div><div class="chat-title">${escapeHtml(item.title)}</div><div class="chat-handle">${escapeHtml(item.online ? "online" : item.handle || "Telegram")}</div></div><div class="header-actions"><span>⌕</span><span>⋮</span></div>`;
  }
  function renderMessages() {
    const content = state.messages.length ? `<div class="day-divider">Today</div>${state.messages.map((message) => `<div class="message-row ${message.direction === "outgoing" ? "outgoing" : ""}"><span class="message-avatar">${escapeHtml(message.initials || "TG")}</span><div class="bubble"><div class="message-text">${escapeHtml(message.text)}</div>${message.media ? `<div class="message-media">▣ ${escapeHtml(message.media.filename || message.media.type || "document")}</div>` : ""}<span class="message-meta">${escapeHtml(message.time || "")}${message.direction === "outgoing" ? "  ✓✓" : ""}</span></div></div>`).join("")}` : `<div class="empty-state">${escapeHtml(tr("noMessages"))}</div>`;
    $("#message-history").innerHTML = content;
    $("#message-history").scrollTop = $("#message-history").scrollHeight;
  }
  function renderTaskCard() {
    const card = state.taskCard?.card || state.taskCard;
    const status = state.taskCard?.status;
    const unavailable = status === "unavailable" || !card;
    $("#task-source").textContent = state.taskCard?.source || (state.status?.connection === "connected" ? "Telegram MCP surface" : "demo fixture");
    if (unavailable) {
      $("#task-state").textContent = tr("offline"); $("#task-state").className = "state-chip offline"; $("#task-card-content").innerHTML = `<p class="muted">${escapeHtml(state.taskCard?.message || tr("noTask"))}</p>`; $("#task-progress").style.width = "0%"; $("#task-updated").textContent = "—"; return;
    }
    const progress = Number(card.progress || 0); const stateName = progress >= 100 ? "done" : progress > 0 ? "running" : "ready";
    $("#task-state").textContent = tr(stateName); $("#task-state").className = `state-chip ${stateName === "done" ? "done" : ""}`; $("#task-card-content").innerHTML = `<strong>${escapeHtml(card.title || tr("taskCard"))}</strong><div class="task-lines">${(card.lines || []).map((line) => `<span class="task-line">${escapeHtml(line)}</span>`).join("")}</div>`; $("#task-progress").style.width = `${Math.max(0, Math.min(100, progress))}%`; $("#task-updated").textContent = escapeHtml(card.updated || "now");
  }
  function renderAll() { renderConversations(); renderHeader(); renderMessages(); renderTaskCard(); }
  async function selectConversation(chatId) { state.selected = chatId; renderAll(); try { const value = await api(`/api/messages?chat_id=${encodeURIComponent(chatId)}`); state.messages = value.messages || []; renderMessages(); } catch (error) { toast(error.message); } }
  async function load() { try { setStatus(await api("/api/status")); const workspace = await api("/api/workspace"); state.conversations = workspace.conversations || []; state.selected = workspace.selected_chat_id; state.messages = workspace.messages || []; state.taskCard = workspace.task_card || null; renderAll(); } catch (error) { setStatus({ connection: "offline", label: tr("offline"), tools: [], mcp: { error: error.message } }); toast(error.message); } }
  async function sendMessage(event) { event.preventDefault(); const text = $("#message-input").value.trim(); const path = $("#file-path").value.trim(); if (!text && !path) { toast(tr("writeMessage")); return; } const body = { chat_id: state.selected, text }; if (path) body.media = { type: "document", path }; $("#send-button").disabled = true; try { await api("/api/send", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body) }); $("#message-input").value = ""; $("#file-path").value = ""; $("#attachment-preview").classList.add("hidden"); await selectConversation(state.selected); toast(tr("sent")); } catch (error) { toast(error.message); } finally { $("#send-button").disabled = false; } }
  let toastTimer;
  function toast(message) { const node = $("#toast"); node.textContent = message; node.classList.add("visible"); clearTimeout(toastTimer); toastTimer = setTimeout(() => node.classList.remove("visible"), 3000); }
  document.querySelectorAll(".language").forEach((button) => button.addEventListener("click", () => { state.lang = button.dataset.lang; applyLanguage(); }));
  $("#composer").addEventListener("submit", sendMessage); $("#conversation-filter").addEventListener("input", renderConversations); $("#refresh-button").addEventListener("click", load); $("#new-conversation").addEventListener("click", () => toast("Demo keeps conversations deterministic."));
  $("#message-input").addEventListener("keydown", (event) => { if (event.key === "Enter" && !event.shiftKey) { event.preventDefault(); $("#composer").requestSubmit(); } });
  $("#attach-button").addEventListener("click", () => $("#file-picker").click()); $("#file-picker").addEventListener("change", (event) => { const file = event.target.files[0]; if (!file) return; state.fileName = file.name; $("#attachment-preview").innerHTML = `▣ ${escapeHtml(file.name)}<button type="button" aria-label="Remove">×</button>`; $("#attachment-preview").classList.remove("hidden"); $("#attachment-preview button").addEventListener("click", () => $("#attachment-preview").classList.add("hidden")); toast(tr("fileSelected")); });
  $("#emoji-button").addEventListener("click", () => { const input = $("#message-input"); input.value += input.value ? " 🙂" : "🙂"; input.focus(); });
  applyLanguage(); load();
})();
