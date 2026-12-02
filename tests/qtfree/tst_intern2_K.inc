// Agent K (BACKEND-GAPS-FE): the signatures of the calls loomd added, against Roon.Broker.Api.Remote's TypeDirectory
// strings (client decompile) verbatim. Included by tst_intern2.cpp.

TEST_CASE(gapSignaturesK)
{
    using loom::intern2::methodSignature;
    CHECK_EQ(methodSignature("Playlist", "GetItems", {"Sooid", "PlaylistItemQueryCriteria", "ResultCallback<Query<PlaylistItem>>"}),
             std::string("Sooloos.Broker.Api.Playlist::GetItems(System.Sooid, Sooloos.Broker.Api.PlaylistItemQueryCriteria, "
                         "Base.ResultCallback<Sooloos.Broker.Api.Query<Sooloos.Broker.Api.PlaylistItem>>)"));
    CHECK_EQ(methodSignature("Playlists", "InsertMediaUnified", {"Playlist", "PlaylistInsertionParameters", "ResultCallback<PlaylistInsertionResult>"}),
             std::string("Sooloos.Broker.Api.Playlists::InsertMediaUnified(Sooloos.Broker.Api.Playlist, Sooloos.Broker.Api.PlaylistInsertionParameters, "
                         "Base.ResultCallback<Sooloos.Broker.Api.PlaylistInsertionResult>)"));
    CHECK_EQ(methodSignature("Library", "GetWorkEditInfo", {"IEnumerable<WorkBase>", "ResultCallback<IList<WorkEditInfo>>"}),
             std::string("Sooloos.Broker.Api.Library::GetWorkEditInfo(System.Collections.Generic.IEnumerable<Sooloos.Broker.Api.WorkBase>, "
                         "Base.ResultCallback<System.Collections.Generic.IList<Sooloos.Broker.Api.WorkEditInfo>>)"));
    CHECK_EQ(methodSignature("Library", "GetOneBoxComposerTopEnsembles", {"PerformerLite", "Sooid", "ResultCallback<DataList<PerformerWithExtras>>"}),
             std::string("Sooloos.Broker.Api.Library::GetOneBoxComposerTopEnsembles(Sooloos.Broker.Api.PerformerLite, System.Sooid, "
                         "Base.ResultCallback<Sooloos.Broker.Api.DataList<Sooloos.Broker.Api.PerformerWithExtras>>)"));
}
