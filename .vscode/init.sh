#!/bin/bash

#
# Remote Debug Project init script v 1.3
# 

WORKSPACE="${WORKSPACE:-$(pwd)}"
echo "Remote Debug Project initializing on $WORKSPACE"

# --- Parametres ---
read -p "Target IP: " TARGET_IP
read -p "Target User: " TARGET_USER
read -p "Binary Name: " BINARY_NAME
read -p "Debug Port [2345]: " DEBUG_PORT
DEBUG_PORT="${DEBUG_PORT:-2345}"

# --- Folders ---
mkdir -p .sysroot/usr/include
mkdir -p .sysroot/usr/local/include
mkdir -p .sysroot/usr/local/cuda/include/
mkdir -p .vscode
mkdir -p build

# --- ssh_config ---
cat > .vscode/ssh_config <<EOF
Host project-target
    HostName ${TARGET_IP}
    User ${TARGET_USER}
    IdentityFile ~/.ssh/id_rsa
    ServerAliveInterval 60
EOF
echo "  .vscode/ssh_config created"

# --- settings.json ---
cat > .vscode/settings.json <<EOF
{
    "remoteProject.targetIp": "${TARGET_IP}",
    "remoteProject.targetDebuggerPort": ${DEBUG_PORT},
    "remoteProject.targetUser": "${TARGET_USER}",
    "remoteProject.projectName": "\${workspaceFolderBasename}",
    "remoteProject.binaryName": "${BINARY_NAME}",
    "remoteProject.args": ""
}
EOF
echo "  .vscode/settings.json created"

# --- settings.json.example ---
cat > .vscode/settings.json.example <<EOF
{
    "remoteProject.targetIp": "",
    "remoteProject.targetDebuggerPort": 2345,
    "remoteProject.targetUser": "",
    "remoteProject.projectName": "\${workspaceFolderBasename}",
    "remoteProject.binaryName": "",
    "remoteProject.args": ""
}
EOF
echo "  .vscode/settings.json.example created"

# --- .gitignore ---
cat > .gitignore <<EOF
.sysroot/
.vscode/ssh_config
.vscode/settings.json
build/
EOF
echo "  .gitignore created"

echo ""
echo "---------------------------Attention---------------------------"
echo ""
echo "* add the privilege to sudoers for gdbserver on target"
echo "   sudo visudo -f /etc/sudoers.d/gdbserver"
echo "      ${TARGET_USER} ALL=(ALL) NOPASSWD: /usr/bin/gdbserver"
echo ""
echo "* create folder /home/${TARGET_USER}/projects" on target
echo ""
echo "* Run ^sync sysroot from target' task before first build"
echo ""
echo "----------------------------------------------------------------"
echo ""
echo "Remote Debug Project initialized."
echo ""
