// The code editor, bundled into public/editor.js by build.js.
import {EditorState} from '@codemirror/state';
import {EditorView, keymap, lineNumbers} from '@codemirror/view';
import {defaultKeymap, history, historyKeymap, indentWithTab} from '@codemirror/commands';
import {HighlightStyle, indentUnit, syntaxHighlighting} from '@codemirror/language';
import {cpp} from '@codemirror/lang-cpp';
import {tags} from '@lezer/highlight';

const colors = HighlightStyle.define([
  {tag: tags.keyword, color: '#70359a'},
  {tag: tags.function(tags.variableName), color: '#1857a0'},
  {tag: tags.string, color: '#22683c'},
  {tag: [tags.number, tags.bool, tags.null], color: '#9b4322'},
  {tag: tags.operator, color: '#674468'},
  {tag: tags.comment, color: '#5d6c66', fontStyle: 'italic'}
]);

export function createEditor(parent, source, onChange) {
  return new EditorView({
    parent,
    doc: source,
    extensions: [
      lineNumbers(),
      cpp(),
      syntaxHighlighting(colors),
      indentUnit.of('    '),
      EditorState.tabSize.of(4),
      history(),
      keymap.of([indentWithTab, ...defaultKeymap, ...historyKeymap]),
      EditorView.contentAttributes.of({
        tabindex: '0',
        'aria-label': 'C++ source',
        'aria-multiline': 'true',
        spellcheck: 'false',
        autocapitalize: 'off',
        autocorrect: 'off'
      }),
      EditorView.updateListener.of(update => {
        if (update.docChanged) onChange(update.state.doc.toString());
      })
    ]
  });
}
