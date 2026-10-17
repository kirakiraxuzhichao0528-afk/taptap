// ExportGroupLayersToPNG.jsx
// 选择 PSD 中的一个或全部顶层图层组，将组内每个子图层分别导出为透明 PNG。
// 每个顶层组导出到以组名命名的子文件夹；可选择裁切和导出组的合并图。
//
// 使用方法：
// 1. 打开你的 PSD 文件
// 2. 文件 -> 脚本 -> 浏览... -> 选择这个 .jsx 文件
// 3. 选择一个顶层组，或勾选导出全部顶层组
// 4. 选择裁切方式及是否导出合并图，再选择导出目标目录
// 5. 脚本按组名建立子文件夹并逐层导出，完成后恢复所有图层原始可见性

#target photoshop

function main() {
    if (app.documents.length === 0) {
        alert("没有打开任何文档。");
        return;
    }

    var doc = app.activeDocument;

    // 收集所有顶层图层组（LayerSet）
    var topGroups = [];
    for (var i = 0; i < doc.layerSets.length; i++) {
        topGroups.push(doc.layerSets[i]);
    }

    if (topGroups.length === 0) {
        alert("当前文档没有找到任何顶层图层组。");
        return;
    }

    // 弹出选择框，列出所有顶层组名称
    var groupNames = [];
    for (var i = 0; i < topGroups.length; i++) {
        groupNames.push(topGroups[i].name);
    }

    var groupChoice = showGroupPicker(groupNames);
    if (groupChoice === null) {
        return; // 用户取消
    }

    var exportOptions = showExportOptions();
    if (exportOptions === null) {
        return; // 用户取消
    }

    var destFolder = Folder.selectDialog("选择导出目标文件夹");
    if (destFolder === null) {
        return; // 用户取消
    }

    // 记录整个文档顶层可见性；即使某组导出失败，也要恢复原 PSD。
    var originalDocVisibility = [];
    for (var i = 0; i < doc.layers.length; i++) {
        originalDocVisibility.push(doc.layers[i].visible);
    }
    var selectedGroups = [];
    if (groupChoice.allGroups) {
        for (var i = 0; i < topGroups.length; i++) {
            selectedGroups.push(topGroups[i]);
        }
    } else {
        selectedGroups.push(topGroups[groupChoice.index]);
    }

    var usedFolderNames = {};
    var processedGroups = 0;
    var exportedCount = 0;
    var mergedCount = 0;
    var errorLog = [];
    try {
        for (var g = 0; g < selectedGroups.length; g++) {
            var group = selectedGroups[g];
            var baseName = sanitizeFileName(group.name);
            if (baseName === "") {
                baseName = "未命名组";
            }
            var folderName = baseName;
            var suffix = 2;
            while (usedFolderNames["$" + folderName]) {
                folderName = baseName + "_" + suffix;
                suffix++;
            }
            usedFolderNames["$" + folderName] = true;
            var groupFolder = new Folder(destFolder.fsName + "/" + folderName);
            if (!groupFolder.exists && !groupFolder.create()) {
                errorLog.push(group.name + ": 无法创建导出文件夹");
                continue;
            }

            try {
                var result = exportGroup(doc, group, groupFolder, exportOptions);
                processedGroups++;
                exportedCount += result.exportedCount;
                mergedCount += result.mergedCount;
                for (var e = 0; e < result.errors.length; e++) {
                    errorLog.push(group.name + ": " + result.errors[e]);
                }
            } catch (e) {
                errorLog.push(group.name + ": " + e.message);
            }
        }
    } finally {
        for (var i = 0; i < doc.layers.length; i++) {
            doc.layers[i].visible = originalDocVisibility[i];
        }
        app.activeDocument = doc;
    }

    var summary = "导出完成。\n处理图层组: " + processedGroups + "/" + selectedGroups.length + "\n裁切方式: " + (exportOptions.trimTransparent ? "沿非透明内容边缘裁切" : "保持原画布尺寸") + "\n单图层 PNG: " + exportedCount;
    summary += "\n全组合并图: " + (exportOptions.exportMergedGroup ? mergedCount : "未选择导出");
    if (errorLog.length > 0) {
        summary += "\n\n失败:\n" + errorLog.join("\n");
    }
    alert(summary);
}

function exportGroup(doc, targetGroup, destFolder, exportOptions) {
    var allNodes = [];
    var leafEntries = [];
    var usedFileNames = {};
    collectLayers(targetGroup, [], allNodes, leafEntries);

    var result = { exportedCount: 0, mergedCount: 0, errors: [] };
    if (leafEntries.length === 0) {
        result.errors.push("组内没有可导出的图层");
        return result;
    }

    try {
        for (var i = 0; i < doc.layers.length; i++) {
            doc.layers[i].visible = false;
        }
        targetGroup.visible = true;

        for (var i = 0; i < leafEntries.length; i++) {
            var entry = leafEntries[i];
            var layer = entry.layer;
            try {
                for (var j = 0; j < allNodes.length; j++) {
                    allNodes[j].layer.visible = false;
                }
                for (var a = 0; a < entry.ancestors.length; a++) {
                    entry.ancestors[a].visible = true;
                }
                layer.visible = true;
                var fileName = uniqueBaseName(layer.name, usedFileNames) + ".png";
                var exportFile = new File(destFolder.fsName + "/" + fileName);
                var pngOptions = new PNGSaveOptions();
                pngOptions.compression = 6;
                pngOptions.interlaced = false;
                exportPNG(doc, exportFile, pngOptions, exportOptions.trimTransparent);
                result.exportedCount++;
            } catch (e) {
                result.errors.push(layer.name + ": " + e.message);
            }
        }

        if (exportOptions.exportMergedGroup) {
            try {
                for (var i = 0; i < allNodes.length; i++) {
                    allNodes[i].layer.visible = true;
                }
                var previewBaseName = sanitizeFileName(targetGroup.name);
                if (usedFileNames["$" + previewBaseName]) {
                    previewBaseName += "_合并";
                }
                var previewFile = new File(destFolder.fsName + "/" + uniqueBaseName(previewBaseName, usedFileNames) + ".png");
                var previewOptions = new PNGSaveOptions();
                previewOptions.compression = 6;
                previewOptions.interlaced = false;
                exportPNG(doc, previewFile, previewOptions, exportOptions.trimTransparent);
                result.mergedCount++;
            } catch (e) {
                result.errors.push("合并图: " + e.message);
            }
        }
    } finally {
        for (var i = 0; i < allNodes.length; i++) {
            allNodes[i].layer.visible = allNodes[i].originalVisible;
        }
    }
    return result;
}

// 递归收集子文件夹中的实际图层，并保存原始显示状态。
function collectLayers(group, ancestors, allNodes, leafEntries) {
    for (var i = 0; i < group.layers.length; i++) {
        var layer = group.layers[i];
        allNodes.push({ layer: layer, originalVisible: layer.visible });
        if (layer.typename === "LayerSet") {
            var nextAncestors = ancestors.slice(0);
            nextAncestors.push(layer);
            collectLayers(layer, nextAncestors, allNodes, leafEntries);
        } else {
            leafEntries.push({ layer: layer, ancestors: ancestors.slice(0) });
        }
    }
}

// 仅在副本文档中裁切，避免改变原 PSD 的画布和图层坐标。
function exportPNG(sourceDoc, exportFile, pngOptions, trimTransparent) {
    if (!trimTransparent) {
        sourceDoc.saveAs(exportFile, pngOptions, true, Extension.LOWERCASE);
        if (!exportFile.exists) {
            throw new Error("Photoshop 未生成 PNG 文件: " + exportFile.fsName);
        }
        return;
    }

    var exportDoc = null;
    try {
        exportDoc = sourceDoc.duplicate();
        exportDoc.trim(TrimType.TRANSPARENT, true, true, true, true);
        exportDoc.saveAs(exportFile, pngOptions, true, Extension.LOWERCASE);
        if (!exportFile.exists) {
            throw new Error("Photoshop 未生成 PNG 文件: " + exportFile.fsName);
        }
    } finally {
        if (exportDoc !== null) {
            exportDoc.close(SaveOptions.DONOTSAVECHANGES);
        }
        app.activeDocument = sourceDoc;
    }
}

// 返回导出选项对象；取消返回 null。
function showExportOptions() {
    var dlg = new Window("dialog", "选择 PNG 导出选项");
    dlg.orientation = "column";
    dlg.alignChildren = "left";

    dlg.add("statictext", undefined, "请选择导出时的裁切方式：");
    var keepCanvas = dlg.add("radiobutton", undefined, "不裁切：保持原文档画布尺寸和坐标");
    var trimEdges = dlg.add("radiobutton", undefined, "沿图片边缘裁切：去掉四周透明区域");
    keepCanvas.value = true;

    var exportMergedGroup = dlg.add("checkbox", undefined, "额外导出每个组的合并图（文件名为组名）");
    exportMergedGroup.value = true;

    var buttons = dlg.add("group");
    buttons.alignment = "right";
    buttons.add("button", undefined, "取消", { name: "cancel" });
    buttons.add("button", undefined, "确定", { name: "ok" });

    if (dlg.show() !== 1) {
        return null;
    }
    return {
        trimTransparent: trimEdges.value,
        exportMergedGroup: exportMergedGroup.value
    };
}

// 选择一个顶层组或全部顶层组；取消返回 null。
function showGroupPicker(names) {
    var dlg = new Window("dialog", "选择导出范围");
    dlg.orientation = "column";
    dlg.alignChildren = "fill";

    var exportAll = dlg.add("checkbox", undefined, "导出所有顶层文件夹");
    dlg.add("statictext", undefined, "或者选择一个顶层文件夹：");

    var list = dlg.add("listbox", undefined, names);
    list.selection = 0;
    list.preferredSize.height = 200;
    list.preferredSize.width = 300;
    exportAll.onClick = function () {
        list.enabled = !exportAll.value;
    };

    var btnGroup = dlg.add("group");
    btnGroup.alignment = "right";
    var cancelBtn = btnGroup.add("button", undefined, "取消", { name: "cancel" });
    var okBtn = btnGroup.add("button", undefined, "确定", { name: "ok" });

    var result = null;
    okBtn.onClick = function () {
        if (exportAll.value || list.selection !== null) {
            result = { allGroups: exportAll.value, index: exportAll.value ? -1 : list.selection.index };
        }
        dlg.close();
    };
    cancelBtn.onClick = function () {
        result = null;
        dlg.close();
    };

    dlg.show();
    return result;
}

// 清理文件名中 Windows 不允许的字符
function sanitizeFileName(name) {
    return name.replace(/[\\\/:*?"<>|]/g, "_");
}

// 同一组内遇到重名图层时添加序号，避免覆盖已经导出的 PNG。
function uniqueBaseName(name, usedNames) {
    var baseName = sanitizeFileName(name);
    if (baseName === "") {
        baseName = "未命名图层";
    }
    var candidate = baseName;
    var suffix = 2;
    while (usedNames["$" + candidate]) {
        candidate = baseName + "_" + suffix;
        suffix++;
    }
    usedNames["$" + candidate] = true;
    return candidate;
}

main();
