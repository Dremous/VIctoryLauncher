#include "pch.h"
#include "Pages/ProjectsPage.xaml.h"
#include "ProjectsPage.g.cpp"

#include "Core/AppContext.h"
#include "Core/Log.h"
#include "Core/PortWatch.h"
#include "Core/Util.h"
#include "MainWindow.xaml.h"

using namespace winrt;
using namespace winrt::Microsoft::UI;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Media;
using winrt::Windows::UI::Color;
using namespace ::VictoryLauncher::Core;

namespace winrt::VictoryLauncher::implementation
{
    namespace
    {
        Style StyleFor(const wchar_t* key)
        {
            auto resources = Application::Current().Resources();
            return resources.Lookup(box_value(hstring(key))).as<Style>();
        }

        Brush BrushFor(const wchar_t* key)
        {
            auto resources = Application::Current().Resources();
            try
            {
                return resources.Lookup(box_value(hstring(key))).as<Brush>();
            }
            catch (...)
            {
                return SolidColorBrush(ColorHelper::FromArgb(0xFF, 0x80, 0x80, 0x80));
            }
        }

        TextBlock MakeText(std::wstring text, const wchar_t* style, double size = 0)
        {
            TextBlock block;
            block.Text(hstring(text));
            if (style)
            {
                block.Style(StyleFor(style));
            }
            if (size > 0)
            {
                block.FontSize(size);
            }
            return block;
        }

        Border MakeBadge(std::wstring text, Color background, Color foreground)
        {
            Border badge;
            badge.Background(SolidColorBrush(background));
            badge.CornerRadius(CornerRadius{4, 4, 4, 4});
            badge.Padding(Thickness{8, 3, 8, 3});
            badge.VerticalAlignment(VerticalAlignment::Center);
            auto label = MakeText(text, nullptr, 10);
            label.FontWeight(winrt::Windows::UI::Text::FontWeights::SemiBold());
            label.Foreground(SolidColorBrush(foreground));
            badge.Child(label);
            return badge;
        }

        Color StatusColor(const PortProject& project)
        {
            if (project.nuked || project.missing)
            {
                return ColorHelper::FromArgb(0xFF, 0xD1, 0x34, 0x38);
            }
            if (!project.hasPublicRepo || project.archived)
            {
                return ColorHelper::FromArgb(0xFF, 0xB8, 0x75, 0x03);
            }
            return ColorHelper::FromArgb(0xFF, 0x16, 0x80, 0x3C);
        }
    }

    ProjectsPage::ProjectsPage()
    {
        InitializeComponent();
        if (FilterCombo())
        {
            FilterCombo().SelectedIndex(0);
        }
    }

    void ProjectsPage::OnLoaded(IInspectable const&, RoutedEventArgs const&)
    {
        Reload();
        const auto& catalog = AppContext::Get().Catalog();
        if (!catalog.ok || catalog.fromSnapshot || catalog.projects.empty())
        {
            FetchCatalogAsync();
        }
    }

    void ProjectsPage::Reload()
    {
        const auto& catalog = AppContext::Get().Catalog();
        TotalText().Text(hstring(std::to_wstring(catalog.projects.size())));

        int playable = 0;
        int adapted = 0;
        int publicRepos = 0;
        for (const auto& project : catalog.projects)
        {
            if (project.score.playable) ++playable;
            if (project.adapter.known) ++adapted;
            if (project.hasPublicRepo && !project.nuked && !project.missing && !project.archived) ++publicRepos;
        }
        PlayableText().Text(hstring(std::to_wstring(playable)));
        AdaptedText().Text(hstring(std::to_wstring(adapted)));
        PublicText().Text(hstring(std::to_wstring(publicRepos)));

        std::wstring updated = catalog.updated.empty() ? L"更新时间未知" : (L"PortWatch 更新 " + catalog.updated);
        updated += L" · 来源 " + (catalog.source.empty() ? L"未知" : catalog.source);
        UpdatedText().Text(hstring(updated));

        if (!catalog.error.empty())
        {
            StatusText().Text(hstring(catalog.error + L" 当前显示缓存/内置数据。"));
        }
        else if (catalog.fromSnapshot)
        {
            StatusText().Text(L"当前显示内置快照。点击右上角刷新获取 PortWatch 最新数据。");
        }
        else if (catalog.fromCache)
        {
            StatusText().Text(L"当前显示本地缓存。点击右上角刷新获取最新数据。");
        }
        else
        {
            StatusText().Text(L"已从 PortWatch 获取最新目录。");
        }

        std::vector<const PortProject*> visible;
        for (const auto& project : catalog.projects)
        {
            if (Matches(project))
            {
                visible.push_back(&project);
            }
        }
        std::stable_sort(visible.begin(), visible.end(), [](const PortProject* left, const PortProject* right)
        {
            if (left->score.score != right->score.score)
            {
                return left->score.score > right->score.score;
            }
            return left->stars > right->stars;
        });

        ProjectHost().Children().Clear();
        for (const PortProject* project : visible)
        {
            ProjectHost().Children().Append(BuildProjectCard(*project));
        }
        EmptyText().Visibility(visible.empty() ? Visibility::Visible : Visibility::Collapsed);
    }

    bool ProjectsPage::Matches(const PortProject& project)
    {
        std::wstring filter = selectedFilter_;
        if (filter == L"playable" && !project.score.playable)
        {
            return false;
        }
        if (filter == L"adapted" && !project.adapter.known)
        {
            return false;
        }
        if (filter == L"public" && (!project.hasPublicRepo || project.nuked || project.missing || project.archived))
        {
            return false;
        }
        std::wstring query = ToLower(Trim(std::wstring(SearchBox().Text())));
        if (query.empty())
        {
            return true;
        }
        std::wstring haystack = ToLower(project.name + L" " + project.repo + L" " + project.summary + L" " +
                                       project.approach + L" " + project.adapter.label);
        return haystack.find(query) != std::wstring::npos;
    }

    Border ProjectsPage::BuildProjectCard(const PortProject& project)
    {
        Border card;
        card.Style(StyleFor(L"AppCard"));
        card.Padding(Thickness{18, 16, 18, 16});

        Grid layout;
        layout.ColumnSpacing(16);
        auto scoreColumn = ColumnDefinition{};
        scoreColumn.Width(GridLength(96));
        auto mainColumn = ColumnDefinition{};
        mainColumn.Width(GridLength(1, GridUnitType::Star));
        auto actionColumn = ColumnDefinition{};
        actionColumn.Width(GridLength(166));
        layout.ColumnDefinitions().Append(scoreColumn);
        layout.ColumnDefinitions().Append(mainColumn);
        layout.ColumnDefinitions().Append(actionColumn);

        StackPanel scorePanel;
        scorePanel.Spacing(4);
        scorePanel.VerticalAlignment(VerticalAlignment::Top);
        auto scoreLine = StackPanel{};
        scoreLine.Orientation(Orientation::Horizontal);
        scoreLine.Spacing(2);
        auto scoreText = MakeText(Fmt(L"%.1f", project.score.score), nullptr, 28);
        scoreText.FontWeight(winrt::Windows::UI::Text::FontWeights::Bold());
        scoreLine.Children().Append(scoreText);
        auto percent = MakeText(L"%", L"AppCaption", 12);
        percent.VerticalAlignment(VerticalAlignment::Bottom);
        percent.Margin(Thickness{0, 0, 0, 6});
        scoreLine.Children().Append(percent);
        scorePanel.Children().Append(scoreLine);
        scorePanel.Children().Append(MakeText(L"PortWatch 可游玩度", L"AppCaption", 10));
        auto stage = MakeBadge(project.score.reachedLabel,
                               project.score.playable ? ColorHelper::FromArgb(0xFF, 0xE4, 0xF7, 0xEA) : ColorHelper::FromArgb(0xFF, 0xE4, 0xED, 0xFF),
                               project.score.playable ? ColorHelper::FromArgb(0xFF, 0x16, 0x80, 0x3C) : ColorHelper::FromArgb(0xFF, 0x25, 0x63, 0xEB));
        stage.HorizontalAlignment(HorizontalAlignment::Left);
        scorePanel.Children().Append(stage);
        auto bar = ProgressBar{};
        bar.Minimum(0);
        bar.Maximum(100);
        bar.Value(project.score.score);
        bar.Height(4);
        bar.Margin(Thickness{0, 4, 0, 0});
        scorePanel.Children().Append(bar);
        Grid::SetColumn(scorePanel, 0);
        layout.Children().Append(scorePanel);

        StackPanel main;
        main.Spacing(5);
        auto titleRow = StackPanel{};
        titleRow.Orientation(Orientation::Horizontal);
        titleRow.Spacing(8);
        auto name = MakeText(project.name, L"AppCardTitle", 17);
        titleRow.Children().Append(name);
        auto status = MakeBadge(project.status,
                                project.nuked || project.missing ? ColorHelper::FromArgb(0xFF, 0xFD, 0xE7, 0xE7) :
                                (!project.hasPublicRepo || project.archived ? ColorHelper::FromArgb(0xFF, 0xFF, 0xF4, 0xD6) : ColorHelper::FromArgb(0xFF, 0xE4, 0xF7, 0xEA)),
                                StatusColor(project));
        titleRow.Children().Append(status);
        if (!project.gpu.empty())
        {
            titleRow.Children().Append(MakeBadge(Join(project.gpu, L" / "), ColorHelper::FromArgb(0xFF, 0xF0, 0xF3, 0xF8), ColorHelper::FromArgb(0xFF, 0x5B, 0x69, 0x7A)));
        }
        main.Children().Append(titleRow);

        if (!project.repo.empty())
        {
            main.Children().Append(MakeText(project.repo + L"  ·  " + project.approach, L"AppCaption", 11));
        }
        else
        {
            main.Children().Append(MakeText(project.approach, L"AppCaption", 11));
        }
        auto summary = MakeText(project.summary, L"AppBody", 13);
        summary.MaxLines(3);
        summary.TextTrimming(TextTrimming::CharacterEllipsis);
        main.Children().Append(summary);

        std::wstring facts = PortMetricText(project);
        facts += L"  ·  " + std::to_wstring(project.stars) + L" stars";
        if (!project.assessedAt.empty())
        {
            facts += L"  ·  评估于 " + project.assessedAt;
        }
        main.Children().Append(MakeText(facts, L"AppCaption", 11));

        std::wstring adapterLine = project.adapter.known ? L"已内置适配：" : L"需要自定义命令：";
        adapterLine += project.adapter.label;
        if (!project.adapter.argumentsTemplate.empty())
        {
            adapterLine += L"  ·  " + project.adapter.argumentsTemplate;
        }
        main.Children().Append(MakeText(adapterLine, L"AppCaption", 11));

        if (!project.statusDetail.empty())
        {
            auto detail = MakeText(project.statusDetail, L"AppCaption", 11);
            detail.MaxLines(2);
            detail.TextTrimming(TextTrimming::CharacterEllipsis);
            main.Children().Append(detail);
        }
        Grid::SetColumn(main, 1);
        layout.Children().Append(main);

        StackPanel actions;
        actions.Spacing(7);
        actions.VerticalAlignment(VerticalAlignment::Top);
        Button select;
        select.Content(box_value(hstring(project.nuked ? L"选择本地副本" : L"选择项目")));
        select.Style(StyleFor(L"AppPrimaryButton"));
        select.HorizontalAlignment(HorizontalAlignment::Stretch);
        select.Tag(box_value(hstring(project.id)));
        select.Click({ this, &ProjectsPage::OnProjectSelect });
        actions.Children().Append(select);

        if (!project.repo.empty())
        {
            Button repoButton;
            repoButton.Content(box_value(hstring(L"打开仓库")));
            repoButton.Style(StyleFor(L"AppSecondaryButton"));
            repoButton.HorizontalAlignment(HorizontalAlignment::Stretch);
            repoButton.Tag(box_value(hstring(L"https://github.com/" + project.repo)));
            repoButton.Click({ this, &ProjectsPage::OnOpenLink });
            actions.Children().Append(repoButton);
        }
        if (!project.proofUrl.empty())
        {
            Button proofButton;
            proofButton.Content(box_value(hstring(L"查看证据")));
            proofButton.Style(StyleFor(L"AppSecondaryButton"));
            proofButton.HorizontalAlignment(HorizontalAlignment::Stretch);
            proofButton.Tag(box_value(hstring(project.proofUrl)));
            proofButton.Click({ this, &ProjectsPage::OnOpenLink });
            actions.Children().Append(proofButton);
        }
        Grid::SetColumn(actions, 2);
        layout.Children().Append(actions);

        card.Child(layout);
        return card;
    }

    void ProjectsPage::OnProjectSelect(IInspectable const& sender, RoutedEventArgs const&)
    {
        auto button = sender.try_as<Button>();
        if (!button)
        {
            return;
        }
        std::wstring id = unbox_value<hstring>(button.Tag()).c_str();
        std::wstring error;
        if (!AppContext::Get().SelectProject(id, error))
        {
            if (auto window = MainWindow::Current())
            {
                window->ShowMessage(L"无法选择项目", error);
            }
            return;
        }
        LogInfo(L"ProjectsPage: selected " + id);
        if (auto window = MainWindow::Current())
        {
            window->UpdateLeftPanel();
            window->NavigateTo(0);
        }
    }

    void ProjectsPage::OnOpenLink(IInspectable const& sender, RoutedEventArgs const&)
    {
        auto button = sender.try_as<Button>();
        if (!button)
        {
            return;
        }
        std::wstring url = unbox_value<hstring>(button.Tag()).c_str();
        if (!url.empty())
        {
            OpenUrl(url);
        }
    }

    void ProjectsPage::OnFilterChanged(IInspectable const&, SelectionChangedEventArgs const&)
    {
        if (auto item = FilterCombo().SelectedItem().try_as<ComboBoxItem>())
        {
            selectedFilter_ = unbox_value<hstring>(item.Tag());
            Reload();
        }
    }

    void ProjectsPage::OnSearchChanged(IInspectable const&, TextChangedEventArgs const&)
    {
        Reload();
    }

    void ProjectsPage::OnRefreshClick(IInspectable const&, RoutedEventArgs const&)
    {
        FetchCatalogAsync();
    }

    void ProjectsPage::FetchCatalogAsync()
    {
        RefreshButton().IsEnabled(false);
        StatusText().Text(L"正在刷新 PortWatch 目录…");
        auto weak = get_weak();
        auto queue = DispatcherQueue();
        std::thread([weak, queue]()
        {
            try { winrt::init_apartment(winrt::apartment_type::multi_threaded); } catch (...) {}
            PortWatchCatalog catalog;
            try
            {
                catalog = FetchPortWatchCatalog();
            }
            catch (...)
            {
                catalog.error = L"刷新 PortWatch 目录时发生异常。";
            }
            queue.TryEnqueue([weak, catalog]()
            {
                if (auto page = weak.get())
                {
                    page->ApplyCatalog(catalog);
                }
            });
        }).detach();
    }

    void ProjectsPage::ApplyCatalog(const PortWatchCatalog& catalog)
    {
        RefreshButton().IsEnabled(true);
        if (!catalog.projects.empty())
        {
            AppContext::Get().SetCatalog(catalog);
        }
        Reload();
        if (!catalog.error.empty())
        {
            StatusText().Text(hstring(catalog.error + L" 已保留当前可用目录。"));
        }
        if (auto window = MainWindow::Current())
        {
            window->UpdateLeftPanel();
        }
    }
}
