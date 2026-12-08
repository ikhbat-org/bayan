# CCC context probe

## cat /tmp/ccc-setup.log

```
ccc-setup: start 2026-12-08T23:44:39Z cwd /home/user uid 0
ccc-setup: wrote /etc/claude-code/managed-settings.json
```

## cat /etc/claude-code/managed-settings.json

```json
{
  "permissions": {
    "deny": [
      "Agent",
      "NotebookEdit",
      "WebSearch",
      "WebFetch",
      "CronCreate",
      "CronDelete",
      "CronList",
      "RemoteTrigger",
      "EnterWorktree",
      "ExitWorktree",
      "EnterPlanMode",
      "ExitPlanMode",
      "PushNotification",
      "SendUserFile",
      "Skill",
      "TaskCreate",
      "TaskGet",
      "TaskList",
      "TaskUpdate",
      "TaskStop",
      "TaskOutput",
      "TodoWrite",
      "Monitor",
      "ListAgents",
      "SendMessage",
      "AskUserQuestion",
      "mcp__Claude_Docs",
      "mcp__claude-artifacts",
      "mcp__claude-code-remote"
    ]
  },
  "disableBundledSkills": true
}
```

## ls -la /etc/claude-code

```
total 12
drwxr-xr-x  2 root root 4096 Dec  8 23:44 .
drwxr-xr-x 82 root root 4096 Dec  8 23:44 ..
-rw-r--r--  1 root root  691 Dec  8 23:44 managed-settings.json
```

## Tools

### Loaded

Artifact
Bash
Edit
Glob
Grep
Read
ReadNotifications
ReportFindings
ScheduleWakeup
SearchPlugins
ShowOnboardingRolePicker
SuggestPluginInstall
SuggestSkills
ToolSearch
Workflow
Write
mcp__apps__call_widget_tool
mcp__apps__list_widget_tools
mcp__apps__read_app_message
mcp__apps__read_widget_context

### Deferred

ArtifactComments
ArtifactData
DesignSync
ListConnectors
ListPlugins
ListSkills
McpTaskCheck
McpTaskResumePolling
McpTaskShowQuestion
SearchMcpRegistry
SearchSkills
SuggestConnectors

Note: the `claude-code-remote` MCP server was listed as still connecting; its tools were not surfaced (and `mcp__claude-code-remote` is denied by managed settings).
