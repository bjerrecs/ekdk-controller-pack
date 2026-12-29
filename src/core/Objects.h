#pragma once
namespace ekdk {
// Screen object types handed back by EuroScope on clicks and drags.
enum Object {Ident=100,MenuButton,RunwayButton,KindButton,MoreButton,FixButton,AirportField,AirportRow,Option,Action,NotesButton,NoteRow,NoteAdd,NotePrevious,NoteNext,Shrink,Shield,RoseButton,GroundMap,GroundSize};
// Results of an edit box.
enum Function {EditDone=200};
constexpr int header=24,row=22;
}
