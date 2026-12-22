# ACP 后台续跑期间保持 Stop 按钮的修改方案

> 状态：已还原，暂未启用。当前 OpenCode 策略允许后台自动任务运行时继续输入，因此发送按钮保持 `Send` 符合现有行为。
> 最后更新：2026-12-22

---

## 1. 背景与现象

使用 OpenCode ACP 代理时，模型可能通过工具启动后台任务（例如 shell 的 `background: true`）：

1. 当前 turn 正常结束，OpenCode 返回 `session/prompt` 结果，Loom 收到 `promptFinished`。
2. Loom 将 `m_turnRunning = false`，按钮从 `Stop` 变为 `Send`。
3. 后台任务完成后，OpenCode 自动注入 synthetic 消息并继续执行同一会话。
4. OpenCode 只发送 `session/update` 流式通知，不会再次发起 `session/prompt`，也没有第二次 `promptFinished`。
5. 此时模型仍在输出，但 Loom 未重新进入运行态，发送按钮仍显示 `Send`，且最后的输出不会触发 `persistAgentBuffer()`。

子代理/子任务续跑走的是同一类 session update 通知，因此也有相同问题。

### 相关代码

- `src/acp/AcpPanel.cpp`
  - `AcpPanel::sendMessage()`：发起 prompt 时设置 `m_turnRunning = true`
  - `AcpPanel::promptFinished` 回调：设置 `m_turnRunning = false`、`persistAgentBuffer()`
  - `AcpPanel::messageChunk` / `thoughtChunk` / `toolCallChanged` / `subagentUpdate`：目前只更新聊天视图，不改变运行态
  - `AcpPanel::updateSendButton()`：根据 `m_turnRunning` 切换 `run`/`stop` 图标和 tooltip
- `src/acp/AcpPanel.h`
- `tests/fixtures/mock_acp_agent.py`
- `tests/ui/test_editor_area.cpp`
- `CMakeLists.txt`（仅测试编译定义）

---

## 2. 目标行为（如需限制后台续跑时）

- `promptFinished` 之后如果再次收到当前会话的流式输出、工具调用或子代理更新，自动重新进入运行态。
- 发送按钮立即切换为 `Stop`，此时点击可取消当前后台续跑。
- 续跑输出结束后，持久化最终消息缓冲区、恢复 `Send` 按钮和任务状态。
- 不影响正常 prompt 生命周期、切换任务、取消和导入历史会话。
- 不将历史会话重放（`session/load`）误判为续跑。

---

## 3. 修改方案

### 3.1 `AcpPanel` 状态与定时器

在 `src/acp/AcpPanel.h` 增加：

```cpp
void noteSessionActivity();
void finishResumedTurn();

QTimer* m_resumedIdleTimer = nullptr;
bool m_resumedTurn = false;
bool m_resumedUpdatesAllowed = false;
```

在 `src/acp/AcpPanel.cpp` 增加常量：

```cpp
namespace {

// OpenCode can resume a session on its own (for example a background shell).
// ACP streams that output without another prompt result, so end the resumed
// turn after output stays quiet for a while.
constexpr int kResumedTurnIdleMs = 8000;

} // namespace
```

构造函数中创建单次触发定时器：

```cpp
m_resumedIdleTimer = new QTimer(this);
m_resumedIdleTimer->setObjectName(QStringLiteral("acpResumedIdleTimer"));
m_resumedIdleTimer->setSingleShot(true);
m_resumedIdleTimer->setInterval(kResumedTurnIdleMs);
connect(m_resumedIdleTimer, &QTimer::timeout, this, &AcpPanel::finishResumedTurn);
```

### 3.2 续跑检测与收尾

新增：

```cpp
void AcpPanel::noteSessionActivity()
{
    if (!m_resumedUpdatesAllowed || m_showingHistory || !m_client || !m_client->isReady() ||
        m_currentTask.id.isEmpty()) {
        return;
    }
    if (!m_turnRunning) {
        m_turnRunning = true;
        m_turnTaskId = m_currentTask.id;
        m_resumedTurn = true;
        setStatus({});
        updateSendButton();
    }
    if (m_resumedTurn && m_resumedIdleTimer) {
        m_resumedIdleTimer->start();
    }
}

void AcpPanel::finishResumedTurn()
{
    if (!m_resumedTurn || !m_turnRunning) {
        return;
    }
    m_resumedTurn = false;
    persistAgentBuffer();
    m_turnRunning = false;
    m_turnTaskId.clear();
    m_currentTask.status = QStringLiteral("ready");
    saveTask();
    updateSendButton();

    if (!m_queue.isEmpty() && m_client) {
        const QString next = m_queue.takeFirst();
        m_chat->addUserMessage(next);
        recordMessage(QStringLiteral("user"), next);
        m_turnRunning = true;
        m_turnTaskId = m_currentTask.id;
        m_resumedUpdatesAllowed = false;
        updateSendButton();
        m_client->sendPrompt(promptWithContext(next), imageContextFiles());
    } else {
        reloadTasks(m_currentTask.id);
    }
}
```

`m_resumedUpdatesAllowed` 用于避免历史重放、已取消/失败的 turn 或错误状态把界面误切回运行态：

- 正常 `sendMessage()`：置为 `false`
- `promptFinished` 且没有排队消息时：`reason == "end_turn"` 时置为 `true`
- 取消、停止、切换任务、`startTask`、`resumeTask`、重新加载 session 时：置为 `false`
- 队列下一条 prompt 发送时：置为 `false`

### 3.3 信号接入

在 `AcpPanel::launchAgent()` 的连接中，以下回调入口调用 `noteSessionActivity()`：

- `AcpClient::messageChunk`
- `AcpClient::thoughtChunk`
- `AcpClient::toolCallChanged`
- `AcpClient::subagentUpdate`
- `AcpClient::permissionRequested`（改成 lambda 后再调用 `handlePermission`）

历史会话重放期间 `AcpClient::isReady()` 尚未为 true，且 `m_showingHistory` 为 true，因此不会被误判。

### 3.4 `promptFinished` 收尾

在 `AcpPanel::promptFinished` 回调中：

```cpp
m_turnTaskId.clear();
if (m_resumedIdleTimer) {
    m_resumedIdleTimer->stop();
}
m_resumedTurn = false;
persistAgentBuffer();
appendLine(tr("[turn finished: %1]").arg(reason));

m_turnRunning = false;
m_currentTask.status = QStringLiteral("ready");
saveTask();
m_reviewButton->setEnabled(true);

if (!m_queue.isEmpty() && m_client) {
    const QString next = m_queue.takeFirst();
    m_chat->addUserMessage(next);
    recordMessage(QStringLiteral("user"), next);
    m_turnRunning = true;
    m_turnTaskId = m_currentTask.id;
    m_resumedUpdatesAllowed = false;
    m_client->sendPrompt(promptWithContext(next), imageContextFiles());
} else {
    m_resumedUpdatesAllowed = reason == QStringLiteral("end_turn");
    reloadTasks(m_currentTask.id);
}
updateSendButton();
```

### 3.5 取消续跑

`AcpPanel::cancelTurn()` 中：

- `m_resumedUpdatesAllowed = false`
- 如果 `m_resumedTurn` 为 true，则停止静默定时器，清空 `m_resumedTurn`、`m_turnRunning`、`m_turnTaskId`
- 仍然执行 `persistAgentBuffer()`、保存状态，并调用 `updateSendButton()`

### 3.6 其余状态清理

在以下位置停止 `m_resumedIdleTimer` 并重置 `m_resumedTurn` / `m_resumedUpdatesAllowed`：

- `AcpPanel::stop()`
- `AcpPanel::startTask()`
- `AcpPanel::launchAgent()` 的 session 复用/就绪分支
- `AcpPanel::sendMessage()`
- `AcpPanel::showTask()`
- `AcpPanel::resumeTask()`
- `AcpPanel::openTask()` 切换运行中任务的分支

---

## 4. 测试方案

### 4.1 Mock Agent

在 `tests/fixtures/mock_acp_agent.py` 增加 `resume` prompt 场景：

```python
if prompt_text == "resume":
    update("agent_message_chunk", content={"type": "text", "text": "background start"})
    send({"jsonrpc": "2.0", "id": request_id, "result": {"stopReason": "end_turn"}})

    def resume():
        time.sleep(0.35)
        update("agent_message_chunk", content={"type": "text", "text": "background resumed"})

    threading.Thread(target=resume, daemon=True).start()
    continue
```

并为 `send()` 增加锁，避免主线程与后台线程同时写 stdout。

### 4.2 UI 测试

在 `tests/ui/test_editor_area.cpp` 增加 `acpBackgroundResumeKeepsStopButton`：

1. 临时设置 `SettingsService::settings().customAgentCommand` 指向 mock ACP agent，测试结束恢复原设置。
2. 创建 `AcpPanel`，选择 `Custom` agent，调用 `New Task`。
3. 输入并发送 `resume`：
   - 确认 prompt 运行期间按钮 tooltip 为 `Stop`
   - 确认 `promptFinished` 后短暂回到 `Send`
   - 后台续跑输出到达后确认按钮重新变为 `Stop`
4. 找到 `acpResumedIdleTimer`，缩短 interval 触发续跑收尾，确认按钮恢复 `Send`。

`CMakeLists.txt` 的 `loom_ui_tests` 需补充：

```cmake
target_compile_definitions(loom_ui_tests PRIVATE
    TEST_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures"
    TEST_PYTHON_EXECUTABLE="${LOOM_TEST_PYTHON}"
)
```

---

## 5. 注意事项

- ACP 协议没有为 OpenCode 的后台续跑提供显式的 turn 结束通知，因此无法精确知道续跑何时结束，当前方案用 **8 秒输出静默定时器** 作为收尾兜底。
- 如果后续要严格限制后台自动任务期间输入，可在此方案基础上：
  - 保持 `Stop` 状态直到静默超时；
  - 或增加配置项控制是否允许后台续跑期间输入/发送。
- 如果只希望允许后台任务运行时继续输入，则不要启用本方案；当前还原后的行为符合 OpenCode 策略。
