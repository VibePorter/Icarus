use ash::{vk, Entry};
use naga::{back::spv, valid};
type Result<T> = std::result::Result<T, Box<dyn std::error::Error>>;

fn shader() -> Result<Vec<u32>> {
    let m = naga::front::wgsl::parse_str(include_str!("triangle.wgsl"))?;
    let info = valid::Validator::new(valid::ValidationFlags::all(), valid::Capabilities::empty())
        .validate(&m)?;
    Ok(spv::write_vec(&m, &info, &Default::default(), None)?)
}

struct Cleanup<F: Fn()>(F);
impl<F: Fn()> Drop for Cleanup<F> {
    fn drop(&mut self) {
        (self.0)()
    }
}

use std::sync::atomic::{AtomicUsize, Ordering};
static ERRORS: AtomicUsize = AtomicUsize::new(0);

unsafe extern "system" fn validation(
    severity: vk::DebugUtilsMessageSeverityFlagsEXT,
    _: vk::DebugUtilsMessageTypeFlagsEXT,
    data: *const vk::DebugUtilsMessengerCallbackDataEXT<'_>,
    _: *mut std::ffi::c_void,
) -> vk::Bool32 {
    use std::io::Write;
    if severity.contains(vk::DebugUtilsMessageSeverityFlagsEXT::ERROR) {
        ERRORS.fetch_add(1, Ordering::Relaxed);
    }
    // Vulkan keeps the message alive until this callback returns.
    let msg = unsafe { std::ffi::CStr::from_ptr((*data).p_message) };
    let _ = writeln!(std::io::stderr(), "{severity:?} {msg:?}");
    vk::FALSE
}

struct Attachment<'a> {
    device: &'a ash::Device,
    image: vk::Image,
    memory: vk::DeviceMemory,
    view: vk::ImageView,
}
impl Drop for Attachment<'_> {
    fn drop(&mut self) {
        // The probe owns these handles, waits before teardown, and uses null
        // handles for any resources not yet created on early return.
        unsafe {
            self.device.destroy_image_view(self.view, None);
            self.device.destroy_image(self.image, None);
            self.device.free_memory(self.memory, None);
        }
    }
}

fn main() -> Result<()> {
    let code = shader()?;
    // Separate device lifetimes also exercise teardown for every case.
    for draws in [&[0][..], &[3], &[0, 3], &[3, 0], &[6]] {
        run(&code, draws)?;
        if ERRORS.load(Ordering::Relaxed) != 0 {
            return Err("Vulkan validation failed".into());
        }
    }
    Ok(())
}

fn run(code: &[u32], draws: &[u32]) -> Result<()> {
    let blend = draws == [6];
    // SAFETY: single thread, no retained host pointers. Guards drop in reverse
    // dependency order and the only submission completes before host access.
    unsafe {
        let entry = Entry::load()?;
        let layer = c"VK_LAYER_KHRONOS_validation";
        let available = entry
            .enumerate_instance_layer_properties()?
            .iter()
            .any(|l| l.layer_name_as_c_str() == Ok(layer));
        if !available && std::env::args().any(|a| a == "--require-validation") {
            return Err("missing Khronos validation layer".into());
        }
        let layers: Vec<_> = available.then_some(layer.as_ptr()).into_iter().collect();
        println!("Khronos validation enabled: {available}");
        let app = vk::ApplicationInfo::default().api_version(vk::API_VERSION_1_3);
        let mut debug = vk::DebugUtilsMessengerCreateInfoEXT::default()
            .message_severity(
                vk::DebugUtilsMessageSeverityFlagsEXT::ERROR
                    | vk::DebugUtilsMessageSeverityFlagsEXT::WARNING,
            )
            .message_type(
                vk::DebugUtilsMessageTypeFlagsEXT::GENERAL
                    | vk::DebugUtilsMessageTypeFlagsEXT::VALIDATION
                    | vk::DebugUtilsMessageTypeFlagsEXT::PERFORMANCE,
            )
            .pfn_user_callback(Some(validation));
        let extensions = [ash::ext::debug_utils::NAME.as_ptr()];
        let mut info = vk::InstanceCreateInfo::default()
            .application_info(&app)
            .enabled_layer_names(&layers);
        if available {
            // Also listen during instance creation and destruction.
            info = info
                .enabled_extension_names(&extensions)
                .push_next(&mut debug);
        }
        let ins = entry.create_instance(&info, None)?;
        let _instance = Cleanup(|| ins.destroy_instance(None));
        let _messenger = if available {
            let utils = ash::ext::debug_utils::Instance::new(&entry, &ins);
            let handle = utils.create_debug_utils_messenger(&debug, None)?;
            Some(Cleanup(move || {
                utils.destroy_debug_utils_messenger(handle, None)
            }))
        } else {
            None
        };
        let format = vk::Format::R8G8B8A8_UNORM;
        let depth_format = vk::Format::D32_SFLOAT;
        let (gpu, q) = ins
            .enumerate_physical_devices()?
            .into_iter()
            .find_map(|g| {
                let props = ins.get_physical_device_properties(g);
                println!(
                    "{:?} API {}.{}",
                    props.device_name_as_c_str(),
                    vk::api_version_major(props.api_version),
                    vk::api_version_minor(props.api_version)
                );
                if props.api_version < vk::API_VERSION_1_3 {
                    return None;
                }
                let mut features = vk::PhysicalDeviceVulkan13Features::default();
                ins.get_physical_device_features2(
                    g,
                    &mut vk::PhysicalDeviceFeatures2::default().push_next(&mut features),
                );
                if features.dynamic_rendering == 0
                    || !ins
                        .get_physical_device_format_properties(g, depth_format)
                        .optimal_tiling_features
                        .contains(vk::FormatFeatureFlags::DEPTH_STENCIL_ATTACHMENT)
                    || !ins
                        .get_physical_device_format_properties(g, format)
                        .linear_tiling_features
                        .contains(
                            vk::FormatFeatureFlags::COLOR_ATTACHMENT
                                | vk::FormatFeatureFlags::COLOR_ATTACHMENT_BLEND,
                        )
                {
                    return None;
                }
                ins.get_physical_device_queue_family_properties(g)
                    .iter()
                    .position(|p| p.queue_flags.contains(vk::QueueFlags::GRAPHICS))
                    .map(|q| (g, q as u32))
            })
            .ok_or("need Vulkan 1.3 dynamic rendering and linear RGBA8 color attachment")?;
        let queues = [vk::DeviceQueueCreateInfo::default()
            .queue_family_index(q)
            .queue_priorities(&[1.])];
        let mut enable = vk::PhysicalDeviceVulkan13Features::default().dynamic_rendering(true);
        let d = ins.create_device(
            gpu,
            &vk::DeviceCreateInfo::default()
                .queue_create_infos(&queues)
                .push_next(&mut enable),
            None,
        )?;
        let _device = Cleanup(|| d.destroy_device(None));
        let queue = d.get_device_queue(q, 0);
        let one = vk::SampleCountFlags::TYPE_1;
        let props = ins.get_physical_device_memory_properties(gpu);
        let color = vk::ImageAspectFlags::COLOR;
        let range = vk::ImageSubresourceRange::default()
            .aspect_mask(color)
            .level_count(1)
            .layer_count(1);
        let depth_range = range.aspect_mask(vk::ImageAspectFlags::DEPTH);
        let create = |format, tiling, usage, range, flags| -> Result<_> {
            let image = d.create_image(
                &vk::ImageCreateInfo::default()
                    .image_type(vk::ImageType::TYPE_2D)
                    .format(format)
                    .extent(vk::Extent3D {
                        width: 64,
                        height: 64,
                        depth: 1,
                    })
                    .mip_levels(1)
                    .array_layers(1)
                    .samples(one)
                    .tiling(tiling)
                    .usage(usage),
                None,
            )?;
            let mut resource = Attachment {
                device: &d,
                image,
                memory: vk::DeviceMemory::null(),
                view: vk::ImageView::null(),
            };
            let req = d.get_image_memory_requirements(image);
            let ty = (0..props.memory_type_count)
                .find(|i| {
                    req.memory_type_bits & (1 << i) != 0
                        && props.memory_types[*i as usize]
                            .property_flags
                            .contains(flags)
                })
                .ok_or("no compatible attachment memory")?;
            let mem = d.allocate_memory(
                &vk::MemoryAllocateInfo::default()
                    .allocation_size(req.size)
                    .memory_type_index(ty),
                None,
            )?;
            resource.memory = mem;
            d.bind_image_memory(image, mem, 0)?;
            let v = d.create_image_view(
                &vk::ImageViewCreateInfo::default()
                    .image(image)
                    .format(format)
                    .view_type(vk::ImageViewType::TYPE_2D)
                    .subresource_range(range),
                None,
            )?;
            resource.view = v;
            Ok((resource, req))
        };
        let (target, req) = create(
            format,
            vk::ImageTiling::LINEAR,
            vk::ImageUsageFlags::COLOR_ATTACHMENT,
            range,
            vk::MemoryPropertyFlags::HOST_VISIBLE | vk::MemoryPropertyFlags::HOST_COHERENT,
        )?;
        let (depth_target, _) = create(
            depth_format,
            vk::ImageTiling::OPTIMAL,
            vk::ImageUsageFlags::DEPTH_STENCIL_ATTACHMENT,
            depth_range,
            vk::MemoryPropertyFlags::empty(),
        )?;
        let (image, mem, view) = (target.image, target.memory, target.view);
        let (depth, depth_view) = (depth_target.image, depth_target.view);
        let module =
            d.create_shader_module(&vk::ShaderModuleCreateInfo::default().code(code), None)?;
        let _module = Cleanup(|| d.destroy_shader_module(module, None));
        let layout = d.create_pipeline_layout(&Default::default(), None)?;
        let _layout = Cleanup(|| d.destroy_pipeline_layout(layout, None));
        let stage = vk::PipelineShaderStageCreateInfo::default().module(module);
        let stages = [
            stage.stage(vk::ShaderStageFlags::VERTEX).name(c"vertex"),
            stage
                .stage(vk::ShaderStageFlags::FRAGMENT)
                .name(c"fragment"),
        ];
        let rect = vk::Rect2D::default().extent(vk::Extent2D {
            width: 64,
            height: 64,
        });
        let formats = [format];
        let mut rendering = vk::PipelineRenderingCreateInfo::default()
            .color_attachment_formats(&formats)
            .depth_attachment_format(depth_format);
        let pipe = d
            .create_graphics_pipelines(
                vk::PipelineCache::null(),
                &[vk::GraphicsPipelineCreateInfo::default()
                    .layout(layout)
                    .stages(&stages)
                    .vertex_input_state(&Default::default())
                    .input_assembly_state(
                        &vk::PipelineInputAssemblyStateCreateInfo::default()
                            .topology(vk::PrimitiveTopology::TRIANGLE_LIST),
                    )
                    .viewport_state(
                        &vk::PipelineViewportStateCreateInfo::default()
                            .viewports(&[vk::Viewport::default()
                                .width(64.)
                                .height(64.)
                                .max_depth(1.)])
                            .scissors(&[rect]),
                    )
                    .rasterization_state(
                        &vk::PipelineRasterizationStateCreateInfo::default().line_width(1.),
                    )
                    .multisample_state(
                        &vk::PipelineMultisampleStateCreateInfo::default()
                            .rasterization_samples(one),
                    )
                    .depth_stencil_state(
                        &vk::PipelineDepthStencilStateCreateInfo::default()
                            .depth_test_enable(true)
                            .depth_write_enable(true)
                            .depth_compare_op(vk::CompareOp::LESS),
                    )
                    .color_blend_state(
                        &vk::PipelineColorBlendStateCreateInfo::default().attachments(&[
                            vk::PipelineColorBlendAttachmentState::default()
                                .blend_enable(blend)
                                .src_color_blend_factor(vk::BlendFactor::SRC_ALPHA)
                                .dst_color_blend_factor(vk::BlendFactor::ONE_MINUS_SRC_ALPHA)
                                .src_alpha_blend_factor(vk::BlendFactor::ONE)
                                .dst_alpha_blend_factor(vk::BlendFactor::ONE_MINUS_SRC_ALPHA)
                                .color_write_mask(vk::ColorComponentFlags::RGBA),
                        ]),
                    )
                    .push_next(&mut rendering)],
                None,
            )
            .map_err(|(_, e)| e)?[0];
        let _pipe = Cleanup(|| d.destroy_pipeline(pipe, None));
        let pool = d.create_command_pool(
            &vk::CommandPoolCreateInfo::default().queue_family_index(q),
            None,
        )?;
        let _pool = Cleanup(|| d.destroy_command_pool(pool, None));
        let cmd = d.allocate_command_buffers(
            &vk::CommandBufferAllocateInfo::default()
                .command_pool(pool)
                .command_buffer_count(1),
        )?[0];
        d.begin_command_buffer(cmd, &Default::default())?;
        use vk::{AccessFlags as A, ImageLayout as L, PipelineStageFlags as S};
        let barrier = vk::ImageMemoryBarrier::default()
            .image(image)
            .subresource_range(range)
            .src_queue_family_index(vk::QUEUE_FAMILY_IGNORED)
            .dst_queue_family_index(vk::QUEUE_FAMILY_IGNORED);
        d.cmd_pipeline_barrier(
            cmd,
            S::TOP_OF_PIPE,
            S::COLOR_ATTACHMENT_OUTPUT | S::EARLY_FRAGMENT_TESTS | S::LATE_FRAGMENT_TESTS,
            Default::default(),
            &[],
            &[],
            &[
                barrier
                    .new_layout(L::COLOR_ATTACHMENT_OPTIMAL)
                    .dst_access_mask(A::COLOR_ATTACHMENT_WRITE | A::COLOR_ATTACHMENT_READ),
                barrier
                    .image(depth)
                    .subresource_range(depth_range)
                    .new_layout(L::DEPTH_STENCIL_ATTACHMENT_OPTIMAL)
                    .dst_access_mask(
                        A::DEPTH_STENCIL_ATTACHMENT_WRITE | A::DEPTH_STENCIL_ATTACHMENT_READ,
                    ),
            ],
        );
        let attachment = vk::RenderingAttachmentInfo::default()
            .image_view(view)
            .image_layout(L::COLOR_ATTACHMENT_OPTIMAL)
            .load_op(vk::AttachmentLoadOp::CLEAR)
            .store_op(vk::AttachmentStoreOp::STORE)
            .clear_value(vk::ClearValue {
                color: vk::ClearColorValue {
                    float32: [0., 0., 1., 1.],
                },
            });
        let depth_attachment = vk::RenderingAttachmentInfo::default()
            .image_view(depth_view)
            .image_layout(L::DEPTH_STENCIL_ATTACHMENT_OPTIMAL)
            .load_op(vk::AttachmentLoadOp::CLEAR)
            .store_op(vk::AttachmentStoreOp::DONT_CARE)
            .clear_value(vk::ClearValue {
                depth_stencil: vk::ClearDepthStencilValue {
                    depth: 1.,
                    stencil: 0,
                },
            });
        d.cmd_begin_rendering(
            cmd,
            &vk::RenderingInfo::default()
                .render_area(rect)
                .depth_attachment(&depth_attachment)
                .layer_count(1)
                .color_attachments(&[attachment]),
        );
        d.cmd_bind_pipeline(cmd, vk::PipelineBindPoint::GRAPHICS, pipe);
        for &first in draws {
            d.cmd_draw(cmd, 3, 1, first, 0);
        }
        d.cmd_end_rendering(cmd);
        d.cmd_pipeline_barrier(
            cmd,
            S::COLOR_ATTACHMENT_OUTPUT,
            S::HOST,
            Default::default(),
            &[],
            &[],
            &[barrier
                .old_layout(L::COLOR_ATTACHMENT_OPTIMAL)
                .new_layout(L::GENERAL)
                .src_access_mask(A::COLOR_ATTACHMENT_WRITE)
                .dst_access_mask(A::HOST_READ)],
        );
        d.end_command_buffer(cmd)?;
        d.queue_submit(
            queue,
            &[vk::SubmitInfo::default().command_buffers(&[cmd])],
            vk::Fence::null(),
        )?;
        d.queue_wait_idle(queue)?;
        let sub = d.get_image_subresource_layout(
            image,
            vk::ImageSubresource::default().aspect_mask(color),
        );
        let ptr = d
            .map_memory(mem, 0, req.size, Default::default())?
            .cast::<u8>();
        let _map = Cleanup(|| d.unmap_memory(mem));
        // All coordinates lie inside the linear level-zero subresource.
        let pixel = |x: u64, y: u64| {
            ptr.add((sub.offset + y * sub.row_pitch + x * 4) as usize)
                .cast::<[u8; 4]>()
                .read()
        };
        let samples = (pixel(0, 0), pixel(32, 32), pixel(16, 48), pixel(16, 16));
        println!("{draws:?} corner, center, lower left, upper left: {samples:?}");
        let blue = [0, 0, 255, 255];
        let inside = |v: [u8; 4]| match draws {
            [3] => v == [0, 255, 0, 255],
            [6] => matches!(v, [127..=128, 0, 127..=128, 255]),
            _ => v == [255, 0, 0, 255],
        };
        if samples.0 != blue || samples.3 != blue || !inside(samples.1) || !inside(samples.2) {
            return Err("readback mismatch".into());
        }
    }
    Ok(())
}

#[test]
fn compile_shader() {
    assert_eq!(shader().unwrap()[0], 0x07230203);
}
